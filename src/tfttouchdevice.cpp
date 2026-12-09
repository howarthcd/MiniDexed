//
// tfttouchdevice.cpp
//
// The panel start-up sequence, the touch read-out and the calibration file format are those of the tonivo-rp project.
//
#include "tfttouchdevice.h"
#include <fatfs/ff.h>
#include <circle/timer.h>
#include <circle/font.h>
#include <fatfs/ff.h>
#include <assert.h>

#define CURSOR_FLAG		0x100
#define NOT_DRAWN		0xFFFF

#define TOUCH_CHIP_SELECT	1
#define TOUCH_SPI_HZ		1000000
#define TOUCH_POLL_US		8000
#define TOUCH_MIN_Z1		20	// pressure below which a "touch" is noise
#define TOUCH_RAW_MIN		15
#define TOUCH_RAW_MAX		4080
#define TOUCH_SAMPLES		5	// per axis; the median is used
#define TOUCH_DOWN_READS	2	// good readings before the finger counts as down
#define TOUCH_UP_READS		4	// bad readings before it counts as lifted
#define STRIP_SLACK		0	// a touch may start this far above the strip

// screen = (a * rawX + b * rawY + c) >> 16, for x and then y. This is tonivo-rp's default map stretched to
// 480 x 320 landscape; SD:/TOUCH480.CAL (six numbers, as tonivo-rp writes it) replaces it.
static const int DefaultCal[6] = { -199, -8785, 34831450, -5408, -290, 22525021 };

// One cell or 8 full lines, three bytes a pixel (the ILI9488 takes only 18-bit colour over SPI).
// A finger cannot travel this far: touches above the strip never count as a swipe.
static const unsigned NoSwipePixels = 100000;

static u8 s_Buffer[CTFTTouchDevice::Width * 8 * 3] __attribute__ ((aligned (64)));

// a copy of every pixel sent (RGB565, 300 KB), for screenshots
static u16 s_Frame[CTFTTouchDevice::Width * CTFTTouchDevice::Height];

CTFTTouchDevice *CTFTTouchDevice::s_pInstance = 0;

boolean CTFTTouchDevice::GetLines (unsigned nFirst, unsigned nCount, u8 *pOut)
{
	if (s_pInstance == 0 || nFirst >= Height || nFirst + nCount > Height)
	{
		return FALSE;
	}
	for (unsigned i = 0; i < nCount * Width; i++)
	{
		u16 usPixel = s_Frame[nFirst * Width + i];
		pOut[2 * i] = (u8) (usPixel >> 8);
		pOut[2 * i + 1] = (u8) usPixel;
	}
	return TRUE;
}

boolean CTFTTouchDevice::InjectTouch (int x, int y, int nDx, unsigned nMs)
{
	if (s_pInstance == 0 || s_pInstance->m_bInject || nMs == 0 || nMs > 5000)
	{
		return FALSE;
	}
	CTFTTouchDevice *p = s_pInstance;
	p->m_nInjectX = x;
	p->m_nInjectY = y;
	p->m_nInjectDx = nDx;
	p->m_nInjectMs = nMs;
	p->m_bInjectStarted = FALSE;
	p->m_bInject = TRUE;
	return TRUE;
}

static u16 Rgb565 (u8 r, u8 g, u8 b)
{
	return (u16) (((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

CTFTTouchDevice::CTFTTouchDevice (CSPIMaster *pSPI, const TSettings &rSettings, unsigned nColumns, unsigned nRows,
				  CSwipeGesture::THandler *pHandler, void *pParam)
:	CCharDevice (nColumns, nRows),
	m_pSPI (pSPI),
	m_Settings (rSettings),
	m_DC (rSettings.nDCPin, GPIOModeOutput),
	m_Reset (rSettings.nResetPin, GPIOModeOutput),
	m_bReady (FALSE),
	m_Font (Font8x16),
	m_nCursorX (0),
	m_nCursorY (0),
	m_bCursorOn (FALSE),
	m_nScan (0),
	m_nDrawnState (-1),
	m_Gesture (rSettings.nSwipePixels, rSettings.nRepeatPixels, rSettings.nLongPressMs, rSettings.nDoubleTapMs,
		   pHandler, pParam, true),
	m_TopGesture (NoSwipePixels, 0, rSettings.nLongPressMs, rSettings.nDoubleTapMs, pHandler, pParam, false,
		     rSettings.nSwipePixels),
	m_nLastPoll (0),
	m_nMs (0),
	m_nMsRemainder (0),
	m_bPressed (FALSE),
	m_bSplashShown (FALSE),
	m_bInject (FALSE),
	m_nInjectX (0), m_nInjectY (0), m_nInjectDx (0), m_nInjectMs (0), m_nInjectStart (0),
	m_bInjectStarted (FALSE),
	m_bInStrip (FALSE),
	m_nGood (0),
	m_nBad (0)
{
	// the backlight stays off (the pin an input) until the first picture is on the screen
	if (m_Settings.nBacklightPin != 0)
	{
		m_Backlight.AssignPin (m_Settings.nBacklightPin);
		m_Backlight.SetMode (GPIOModeInput);
	}
	if (m_Settings.nTouchIRQPin != 0)
	{
		m_TouchIRQ.AssignPin (m_Settings.nTouchIRQPin);
		m_TouchIRQ.SetMode (GPIOModeInputPullUp);
	}

	unsigned nColumnsWide = GetColumns () * m_Font.GetCharWidth ();
	unsigned nRowsHigh = GetRows () * m_Font.GetCharHeight ();
	m_nScaleX = Width / nColumnsWide;
	if (m_nScaleX == 0)
	{
		m_nScaleX = 1;
	}
	m_nScaleY = StripTop / nRowsHigh;
	if (m_nScaleY > m_nScaleX + 1)
	{
		m_nScaleY = m_nScaleX + 1;
	}
	if (m_nScaleY == 0)
	{
		m_nScaleY = 1;
	}
	m_nOriginX = nColumnsWide * m_nScaleX < Width ? (Width - nColumnsWide * m_nScaleX) / 2 : 0;
	m_nOriginY = nRowsHigh * m_nScaleY < StripTop ? (StripTop - nRowsHigh * m_nScaleY) / 2 : 0;

	for (unsigned y = 0; y < CHAR_MAX_ROWS; y++)
	{
		for (unsigned x = 0; x < CHAR_MAX_COLUMNS; x++)
		{
			m_Wanted[y][x] = ' ';
			m_Drawn[y][x] = ' ';
		}
	}
	for (unsigned i = 0; i < 6; i++)
	{
		m_Cal[i] = DefaultCal[i];
	}
}

CTFTTouchDevice::~CTFTTouchDevice (void)
{
	BacklightOff ();
}

boolean CTFTTouchDevice::Initialize (void)
{
	assert (m_pSPI != 0);

	// the whole panel has to fit: at most 60 x 13 characters of 8 x 16
	if (   GetColumns () * m_Font.GetCharWidth () > Width
	    || GetRows () * m_Font.GetCharHeight () > StripTop)
	{
		return FALSE;
	}

	LoadCalibration ();

	m_Reset.Write (HIGH);
	CTimer::SimpleMsDelay (10);
	m_Reset.Write (LOW);
	CTimer::SimpleMsDelay (10);
	m_Reset.Write (HIGH);
	CTimer::SimpleMsDelay (150);

	m_pSPI->SetClock (m_Settings.nSPIClockHz);

	static const u8 Gamma1[] = { 0x00, 0x03, 0x09, 0x08, 0x16, 0x0A, 0x3F, 0x78, 0x4C, 0x09, 0x0A, 0x08, 0x16, 0x1A, 0x0F };
	static const u8 Gamma2[] = { 0x00, 0x16, 0x19, 0x03, 0x0F, 0x05, 0x32, 0x45, 0x46, 0x04, 0x0E, 0x0D, 0x35, 0x37, 0x0F };
	static const u8 Power1[] = { 0x17, 0x15 };
	static const u8 Power2[] = { 0x41 };
	static const u8 Vcom[] = { 0x00, 0x12, 0x80 };
	static const u8 PixelFormat[] = { 0x66 };		// 18 bits
	static const u8 Interface[] = { 0x00 };
	static const u8 FrameRate[] = { 0xA0 };
	static const u8 Inversion[] = { 0x02 };
	static const u8 Function[] = { 0x02, 0x02, 0x3B };
	static const u8 EntryMode[] = { 0xC6 };
	static const u8 Adjust3[] = { 0xA9, 0x51, 0x2C, 0x82 };
	const u8 MadCtl[] = { (u8) (m_Settings.bRotate180 ? 0xE8 : 0x28) };	// landscape, BGR

	Command (0xE0, Gamma1, sizeof Gamma1);
	Command (0xE1, Gamma2, sizeof Gamma2);
	Command (0xC0, Power1, sizeof Power1);
	Command (0xC1, Power2, sizeof Power2);
	Command (0xC5, Vcom, sizeof Vcom);
	Command (0x36, MadCtl, sizeof MadCtl);
	Command (0x3A, PixelFormat, sizeof PixelFormat);
	Command (0xB0, Interface, sizeof Interface);
	Command (0xB1, FrameRate, sizeof FrameRate);
	Command (0xB4, Inversion, sizeof Inversion);
	Command (0xB6, Function, sizeof Function);
	Command (0xB7, EntryMode, sizeof EntryMode);
	Command (0xF7, Adjust3, sizeof Adjust3);
	Command (0x11);						// sleep out
	CTimer::SimpleMsDelay (120);
	Command (0x29);						// display on

	static const TColor Black = { 0, 0, 0 };
	Fill (0, 0, Width, Height, Black);
	if (m_Settings.nTouchIRQPin != 0)
	{
		DrawStrip ();
	}

	m_bReady = TRUE;
	s_pInstance = this;

	return CCharDevice::Initialize ();
}

void CTFTTouchDevice::Update (void)
{
	if (!m_bReady)
	{
		return;
	}

	PollTouch ();
	DrawNext ();
}

// Shows the splash picture from the card, if there is one. FALSE (and nothing drawn) if there is not.
boolean CTFTTouchDevice::ShowSplash (void)
{
	static u8 s_Raw[Width * 8 * 2];
	FIL File;
	if (f_open (&File, "SD:/splash.raw", FA_READ) != FR_OK)
	{
		return FALSE;
	}
	if (f_size (&File) != (FSIZE_t) Width * Height * 2)
	{
		f_close (&File);
		return FALSE;
	}

	for (unsigned nLine = 0; nLine < Height; nLine += 8)
	{
		UINT nRead = 0;
		if (f_read (&File, s_Raw, sizeof s_Raw, &nRead) != FR_OK || nRead != sizeof s_Raw)
		{
			f_close (&File);
			return nLine > 0;
		}
		for (unsigned i = 0; i < Width * 8; i++)
		{
			u16 v = (u16) ((s_Raw[2 * i] << 8) | s_Raw[2 * i + 1]);
			s_Buffer[3 * i] = (u8) ((v >> 11) << 3);
			s_Buffer[3 * i + 1] = (u8) (((v >> 5) & 63) << 2);
			s_Buffer[3 * i + 2] = (u8) ((v & 31) << 3);
			s_Frame[nLine * Width + i] = v;
		}
		SetWindow (0, nLine, Width, 8);
		m_pSPI->Write (0, s_Buffer, Width * 8 * 3);
	}
	f_close (&File);
	return TRUE;
}

void CTFTTouchDevice::Flush (void)
{
	if (!m_bReady)
	{
		return;
	}

	if (!m_bSplashShown)				// once, at the first picture: the splash, then the menu
	{
		m_bSplashShown = TRUE;
		m_pSPI->SetClock (m_Settings.nSPIClockHz);
		if (ShowSplash ())
		{
			if (m_Settings.nBacklightPin != 0)
			{
				m_Backlight.SetMode (GPIOModeOutput);
				m_Backlight.Write (LOW);	// on
			}
			CTimer::SimpleMsDelay (2500);

			static const TColor Black = { 0, 0, 0 };
			Fill (0, 0, Width, Height, Black);
			if (m_Settings.nTouchIRQPin != 0)
			{
				DrawStrip ();
			}
			for (unsigned y = 0; y < CHAR_MAX_ROWS; y++)
			{
				for (unsigned x = 0; x < CHAR_MAX_COLUMNS; x++)
				{
					m_Drawn[y][x] = ' ';
				}
			}
		}
	}

	while (DrawNext ())
	{
	}

	if (m_Settings.nBacklightPin != 0)
	{
		m_Backlight.SetMode (GPIOModeOutput);
		m_Backlight.Write (LOW);			// on
	}
}

void CTFTTouchDevice::BacklightOff (void)
{
	if (m_Settings.nBacklightPin != 0)
	{
		m_Backlight.SetMode (GPIOModeInput);		// the resistor at the transistor holds it off
	}
}

// ---- the character device: only remembers what should be on the screen -------------------------------------------

void CTFTTouchDevice::DevClearCursor (void)			// clear display
{
	for (unsigned y = 0; y < GetRows (); y++)
	{
		for (unsigned x = 0; x < GetColumns (); x++)
		{
			m_Wanted[y][x] = ' ';
		}
	}
}

void CTFTTouchDevice::DevSetCursor (unsigned nCursorX, unsigned nCursorY)
{
	m_nCursorX = nCursorX;
	m_nCursorY = nCursorY;
}

void CTFTTouchDevice::DevSetCursorMode (boolean bVisible)
{
	m_bCursorOn = bVisible;
}

void CTFTTouchDevice::DevSetChar (unsigned nPosX, unsigned nPosY, char chChar)
{
	if (nPosX < GetColumns () && nPosY < GetRows ())
	{
		m_Wanted[nPosY][nPosX] = (u8) chChar;
	}
}

void CTFTTouchDevice::DevUpdateDisplay (void)
{
}

// ---- drawing ------------------------------------------------------------------------------------------------------

void CTFTTouchDevice::Command (u8 uchCommand, const u8 *pData, unsigned nLength)
{
	m_DC.Write (LOW);
	m_pSPI->Write (0, &uchCommand, 1);
	m_DC.Write (HIGH);
	if (nLength != 0)
	{
		m_pSPI->Write (0, pData, nLength);
	}
}

void CTFTTouchDevice::SetWindow (unsigned x, unsigned y, unsigned nWidth, unsigned nHeight)
{
	unsigned x1 = x + nWidth - 1, y1 = y + nHeight - 1;
	const u8 Columns[] = { (u8) (x >> 8), (u8) x, (u8) (x1 >> 8), (u8) x1 };
	const u8 Rows[] = { (u8) (y >> 8), (u8) y, (u8) (y1 >> 8), (u8) y1 };
	Command (0x2A, Columns, sizeof Columns);
	Command (0x2B, Rows, sizeof Rows);
	Command (0x2C);						// pixel data follows
}

void CTFTTouchDevice::Fill (unsigned x, unsigned y, unsigned nWidth, unsigned nHeight, const TColor &rColor)
{
	unsigned nBytes = nWidth * nHeight * 3;
	unsigned nChunk = nBytes < sizeof s_Buffer ? nBytes : sizeof s_Buffer;
	for (unsigned i = 0; i < nChunk; i += 3)
	{
		s_Buffer[i] = rColor.r;
		s_Buffer[i + 1] = rColor.g;
		s_Buffer[i + 2] = rColor.b;
	}

	u16 usPixel = Rgb565 (rColor.r, rColor.g, rColor.b);
	for (unsigned nLine = y; nLine < y + nHeight && nLine < Height; nLine++)
	{
		for (unsigned nColumn = x; nColumn < x + nWidth && nColumn < Width; nColumn++)
		{
			s_Frame[nLine * Width + nColumn] = usPixel;
		}
	}

	SetWindow (x, y, nWidth, nHeight);
	while (nBytes > 0)
	{
		unsigned n = nBytes < nChunk ? nBytes : nChunk;
		m_pSPI->Write (0, s_Buffer, n);
		nBytes -= n;
	}
}

void CTFTTouchDevice::DrawChar (unsigned x, unsigned y, char chChar, unsigned nScaleX, unsigned nScaleY,
				const TColor &rFore, const TColor &rBack, bool bUnderline)
{
	unsigned nCharWidth = m_Font.GetCharWidth ();
	unsigned nCharHeight = m_Font.GetCharHeight ();
	bool bBlock = (u8) chChar == 0xFF;		// the HD44780's full block (the volume bar)

	SetWindow (x, y, nCharWidth * nScaleX, nCharHeight * nScaleY);

	unsigned nUsed = 0;
	for (unsigned nLine = 0; nLine < nCharHeight; nLine++)
	{
		CCharGenerator::TPixelLine Line = m_Font.GetPixelLine (chChar, nLine);
		bool bCursorLine = bUnderline && nLine >= nCharHeight - 2;

		for (unsigned i = 0; i < nScaleY; i++)
		{
			if (nUsed + nCharWidth * nScaleX * 3 > sizeof s_Buffer)
			{
				m_pSPI->Write (0, s_Buffer, nUsed);
				nUsed = 0;
			}
			for (unsigned nColumn = 0; nColumn < nCharWidth * nScaleX; nColumn++)
			{
				bool bSet = bCursorLine || bBlock || m_Font.GetPixel (nColumn / nScaleX, Line);
				const TColor &rColor = bSet ? rFore : rBack;
				unsigned nX = x + nColumn, nY = y + nLine * nScaleY + i;
				if (nX < Width && nY < Height)
				{
					s_Frame[nY * Width + nX] = Rgb565 (rColor.r, rColor.g, rColor.b);
				}
				s_Buffer[nUsed++] = rColor.r;
				s_Buffer[nUsed++] = rColor.g;
				s_Buffer[nUsed++] = rColor.b;
			}
		}
	}
	m_pSPI->Write (0, s_Buffer, nUsed);
}

void CTFTTouchDevice::DrawText (unsigned x, unsigned y, const char *pText, unsigned nScaleX, unsigned nScaleY,
				const TColor &rFore, const TColor &rBack)
{
	for (; *pText != '\0'; pText++, x += m_Font.GetCharWidth () * nScaleX)
	{
		DrawChar (x, y, *pText, nScaleX, nScaleY, rFore, rBack, false);
	}
}

static const struct { u8 r, g, b; } StripColors[] =	// highlight bar: idle, touched, held
{
	{ 0x40, 0x50, 0x70 }, { 0x20, 0xD0, 0xF0 }, { 0xF8, 0xA0, 0x20 }
};

#define BAR_HEIGHT	6

void CTFTTouchDevice::DrawStrip (void)
{
	static const TColor Back = { 0x18, 0x20, 0x30 };
	static const TColor Black = { 0, 0, 0 };
	static const TColor Text = { 0xF0, 0xF0, 0xF0 };
	static const TColor Dim = { 0x90, 0xA0, 0xB8 };

	Fill (0, StripTop, Width, Height - StripTop, Back);
	// the font is 16 pixels tall: at 2 x it is 32, centred in the strip below the status bar
	unsigned nTextY = StripTop + BAR_HEIGHT + (Height - StripTop - BAR_HEIGHT - 32) / 2;
	DrawText (24, nTextY, "<<", 2, 2, Text, Back);
	DrawText (Width - 24 - 2 * 16, nTextY, ">>", 2, 2, Text, Back);
	DrawText ((Width - 5 * 16) / 2, nTextY, "SWIPE", 2, 2, Text, Back);
	// the hint for the touches above the strip goes in the free band over the menu text
	DrawText (8, 4, "TAP=OK 2xTAP=HOME HOLD=BACK", 2, 2, Dim, Black);
	m_nDrawnState = -1;
}

boolean CTFTTouchDevice::DrawNext (void)
{
	m_pSPI->SetClock (m_Settings.nSPIClockHz);

	int nState = (int) m_Gesture.GetState ();
	if ((int) m_TopGesture.GetState () > nState)
	{
		nState = (int) m_TopGesture.GetState ();
	}
	if (m_Settings.nTouchIRQPin != 0 && nState != m_nDrawnState)
	{
		const TColor Color = { StripColors[nState].r, StripColors[nState].g, StripColors[nState].b };
		Fill (0, StripTop, Width, BAR_HEIGHT, Color);
		m_nDrawnState = nState;
		return TRUE;
	}

	unsigned nCells = GetColumns () * GetRows ();
	for (unsigned i = 0; i < nCells; i++)
	{
		unsigned nCell = (m_nScan + i) % nCells;
		unsigned x = nCell % GetColumns (), y = nCell / GetColumns ();

		u16 usWanted = m_Wanted[y][x];
		if (m_bCursorOn && x == m_nCursorX && y == m_nCursorY)
		{
			usWanted |= CURSOR_FLAG;
		}
		if (usWanted == m_Drawn[y][x])
		{
			continue;
		}

		static const TColor White = { 0xF8, 0xF8, 0xF8 };
		static const TColor Black = { 0, 0, 0 };
		unsigned nCellWidth = m_Font.GetCharWidth () * m_nScaleX;
		unsigned nCellHeight = m_Font.GetCharHeight () * m_nScaleY;
		DrawChar (m_nOriginX + x * nCellWidth, m_nOriginY + y * nCellHeight, (char) (usWanted & 0xFF),
			  m_nScaleX, m_nScaleY, White, Black, (usWanted & CURSOR_FLAG) != 0);
		m_Drawn[y][x] = usWanted;
		m_nScan = nCell + 1;
		return TRUE;
	}

	return FALSE;
}

// ---- touch ---------------------------------------------------------------------------------------------------------

void CTFTTouchDevice::LoadCalibration (void)
{
	FIL File;
	if (f_open (&File, "SD:/TOUCH480.CAL", FA_READ) != FR_OK)
	{
		return;
	}
	char Text[160];
	UINT nRead = 0;
	f_read (&File, Text, sizeof Text - 1, &nRead);
	f_close (&File);
	Text[nRead] = '\0';

	int Value[6];
	const char *p = Text;
	for (unsigned i = 0; i < 6; i++)
	{
		while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
		{
			p++;
		}
		bool bNegative = *p == '-';
		if (bNegative)
		{
			p++;
		}
		if (*p < '0' || *p > '9')
		{
			return;					// not six numbers: keep the built-in map
		}
		int nNumber = 0;
		while (*p >= '0' && *p <= '9')
		{
			nNumber = nNumber * 10 + (*p++ - '0');
		}
		Value[i] = bNegative ? -nNumber : nNumber;
	}
	for (unsigned i = 0; i < 6; i++)
	{
		m_Cal[i] = Value[i];
	}
}

unsigned CTFTTouchDevice::Convert (u8 uchCommand)
{
	u8 Out[3] = { uchCommand, 0, 0 };
	u8 In[3] = { 0, 0, 0 };
	m_pSPI->WriteRead (TOUCH_CHIP_SELECT, Out, In, 3);
	return ((((unsigned) In[1] << 8) | In[2]) >> 3) & 0xFFF;
}

static unsigned Median (unsigned *pValues, unsigned nCount)
{
	for (unsigned i = 1; i < nCount; i++)
	{
		for (unsigned j = i; j > 0 && pValues[j] < pValues[j - 1]; j--)
		{
			unsigned t = pValues[j]; pValues[j] = pValues[j - 1]; pValues[j - 1] = t;
		}
	}
	return pValues[nCount / 2];
}

boolean CTFTTouchDevice::Sample (int *pX, int *pY)
{
	m_pSPI->SetClock (TOUCH_SPI_HZ);
	Convert (0xD0);						// the first conversion after a pause is unreliable
	unsigned nZ1 = Convert (0xB0);
	unsigned x[TOUCH_SAMPLES], y[TOUCH_SAMPLES];
	for (unsigned i = 0; i < TOUCH_SAMPLES; i++)
	{
		x[i] = Convert (0xD0);
		y[i] = Convert (0x90);
	}
	m_pSPI->SetClock (m_Settings.nSPIClockHz);

	int nRawX = (int) Median (x, TOUCH_SAMPLES);
	int nRawY = (int) Median (y, TOUCH_SAMPLES);
	if (   nZ1 < TOUCH_MIN_Z1
	    || nRawX <= TOUCH_RAW_MIN || nRawX >= TOUCH_RAW_MAX
	    || nRawY <= TOUCH_RAW_MIN || nRawY >= TOUCH_RAW_MAX)
	{
		return FALSE;
	}

	int nX = (int) (((long long) m_Cal[0] * nRawX + (long long) m_Cal[1] * nRawY + m_Cal[2]) >> 16);
	int nY = (int) (((long long) m_Cal[3] * nRawX + (long long) m_Cal[4] * nRawY + m_Cal[5]) >> 16);
	nX = nX < 0 ? 0 : nX >= (int) Width ? (int) Width - 1 : nX;
	nY = nY < 0 ? 0 : nY >= (int) Height ? (int) Height - 1 : nY;
	if (m_Settings.bRotate180)
	{
		nX = (int) Width - 1 - nX;
		nY = (int) Height - 1 - nY;
	}
	*pX = nX;
	*pY = nY;
	return TRUE;
}

void CTFTTouchDevice::PollTouch (void)
{
	if (m_Settings.nTouchIRQPin == 0)
	{
		return;
	}

	unsigned nTicks = CTimer::Get ()->GetClockTicks ();		// microseconds
	if (nTicks - m_nLastPoll < TOUCH_POLL_US)
	{
		return;
	}
	m_nMsRemainder += nTicks - m_nLastPoll;			// a millisecond count that wraps cleanly
	m_nMs += m_nMsRemainder / 1000;
	m_nMsRemainder %= 1000;
	m_nLastPoll = nTicks;

	if (m_bInject)					// a touch from the web page or a script
	{
		if (!m_bInjectStarted)
		{
			m_bInjectStarted = TRUE;
			m_nInjectStart = m_nMs;
			m_bPressed = TRUE;
			m_bInStrip = m_nInjectY >= (int) StripTop - STRIP_SLACK;
		}
		unsigned nElapsed = m_nMs - m_nInjectStart;
		if (nElapsed < m_nInjectMs)
		{
			int x = m_nInjectX + m_nInjectDx * (int) nElapsed / (int) m_nInjectMs;
			m_Gesture.Update (m_bInStrip, x, m_nMs);
			m_TopGesture.Update (!m_bInStrip, x, m_nMs);
			return;
		}
		m_bInject = FALSE;
		m_bPressed = FALSE;
		m_bInStrip = FALSE;
		m_nGood = m_nBad = 0;
		m_Gesture.Update (false, 0, m_nMs);
		m_TopGesture.Update (false, 0, m_nMs);
		return;
	}

	boolean bPen = m_TouchIRQ.Read () == LOW;
	int x = 0, y = 0;
	if (bPen && Sample (&x, &y))
	{
		m_nBad = 0;
		if (!m_bPressed)
		{
			if (++m_nGood < TOUCH_DOWN_READS)
			{
				return;
			}
			m_bPressed = TRUE;
			m_bInStrip = y >= (int) StripTop - STRIP_SLACK;	// decided where the finger went down
			m_History[0] = m_History[1] = m_History[2] = x;
		}

		// median of the last three positions: one wild reading does not become a swipe
		m_History[0] = m_History[1];
		m_History[1] = m_History[2];
		m_History[2] = x;
		unsigned Last[3] = { (unsigned) m_History[0], (unsigned) m_History[1], (unsigned) m_History[2] };
		m_Gesture.Update (m_bInStrip, (int) Median (Last, 3), m_nMs);
		m_TopGesture.Update (!m_bInStrip, (int) Median (Last, 3), m_nMs);
		return;
	}

	m_nGood = 0;
	if (m_bPressed)
	{
		if (++m_nBad < TOUCH_UP_READS)
		{
			return;
		}
		m_bPressed = FALSE;
		m_bInStrip = FALSE;
	}
	m_Gesture.Update (false, 0, m_nMs);
	m_TopGesture.Update (false, 0, m_nMs);
}
