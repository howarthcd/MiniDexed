//
// tfttouchdevice.cpp
//
// The panels' start-up sequences, the touch read-out, the orientations and the calibration file format are those of
// the tonivo-rp project.
//
#include "tfttouchdevice.h"
#include "uirender.h"
#include <fatfs/ff.h>
#include <circle/timer.h>
#include <circle/util.h>
#include <stdio.h>
#include <assert.h>

#define TOUCH_CHIP_SELECT	1
#define TOUCH_SPI_HZ		1000000
#define TOUCH_POLL_US		8000
#define TOUCH_MIN_Z1		20	// pressure below which a "touch" is noise
#define TOUCH_RAW_MIN		15
#define TOUCH_RAW_MAX		4080
#define TOUCH_SAMPLES		5	// per axis; the median is used
#define TOUCH_DOWN_READS	2	// good readings before the finger counts as down
#define TOUCH_UP_READS		10	// bad readings before it counts as lifted

// At most this many pixels go to the panel per Update() (about 1.5 ms at 32 MHz with the ILI9488's 3 bytes a pixel).
#define SEND_PIXELS		2048

// landscape = (a * rawX + b * rawY + c) >> 16, for x and then y, in the panel's landscape pixels: tonivo-rp's map for
// the MSP2807 (320 x 240), and the same stretched to 480 x 320. A calibration written by tonivo-rp replaces it
// (TOUCH480.CAL for the 480 x 320 panel, TOUCH.CAL for the 320 x 240 one; six numbers, always the landscape map).
static const int DefaultCal320[6] = { -133, -5857, 23220967, -4056, -218, 16893766 };
static const int DefaultCal480[6] = { -199, -8785, 34831450, -5408, -290, 22525021 };

// memory access control for each orientation: landscape, portrait, and each turned 180 degrees (BGR panels)
static const u8 MadCtl[4] = { 0x28, 0x48, 0xE8, 0x88 };

static const unsigned MaxWidth = 480;
static u8 s_Buffer[MaxWidth * 8 * 3] __attribute__ ((aligned (64)));	// 8 full lines of 18-bit colour

CTFTTouchDevice *CTFTTouchDevice::s_pInstance = 0;

unsigned CTFTTouchDevice::GetWidth (void)
{
	return s_pInstance != 0 ? s_pInstance->m_nWidth : 0;
}

unsigned CTFTTouchDevice::GetHeight (void)
{
	return s_pInstance != 0 ? s_pInstance->m_nHeight : 0;
}

boolean CTFTTouchDevice::GetLines (unsigned nFirst, unsigned nCount, u8 *pOut)
{
	CTFTTouchDevice *p = s_pInstance;
	if (p == 0 || nFirst >= p->m_nHeight || nFirst + nCount > p->m_nHeight)
	{
		return FALSE;
	}
	for (unsigned i = 0; i < nCount * p->m_nWidth; i++)
	{
		u16 usPixel = p->m_pFrame[nFirst * p->m_nWidth + i];
		pOut[2 * i] = (u8) (usPixel >> 8);
		pOut[2 * i + 1] = (u8) usPixel;
	}
	return TRUE;
}

boolean CTFTTouchDevice::InjectTouch (int x, int y, int nDx, int nDy, unsigned nMs)
{
	int XY[4] = { x, y, x + nDx, y + nDy };
	return InjectPath (XY, 2, nMs);
}

boolean CTFTTouchDevice::InjectPath (const int *pXY, unsigned nPoints, unsigned nMs)
{
	if (   s_pInstance == 0 || s_pInstance->m_bInject || nMs == 0 || nMs > 10000
	    || nPoints == 0 || nPoints > MaxInjectPoints)
	{
		return FALSE;
	}
	CTFTTouchDevice *p = s_pInstance;
	memcpy (p->m_InjectXY, pXY, 2 * nPoints * sizeof *pXY);
	p->m_nInjectPoints = nPoints;
	p->m_nInjectMs = nMs;
	p->m_bInjectStarted = FALSE;
	p->m_bInject = TRUE;
	return TRUE;
}

CTFTTouchDevice::CTFTTouchDevice (CSPIMaster *pSPI, const TSettings &rSettings, unsigned nColumns, unsigned nRows,
				  CSwipeGesture::THandler *pHandler, void *pParam)
:	CCharDevice (nColumns, nRows),
	m_pSPI (pSPI),
	m_Settings (rSettings),
	m_DC (rSettings.nDCPin, GPIOModeOutput),
	m_Reset (rSettings.nResetPin, GPIOModeOutput),
	m_bReady (FALSE),
	m_pFrame (0),
	m_pWanted (0),
	m_bVerify (FALSE),
	m_bInVerify (FALSE),
	m_pDirtyFrom (0),
	m_pDirtyTo (0),
	m_nScanLine (0),
	m_pRender (0),
	m_nPendingSerial (0),
	m_nRenderedSerial (0),
	m_bHaveScreen (FALSE),
	m_bRendered (FALSE),
	m_bCharsChanged (TRUE),
	m_Touch (pHandler, pParam),
	m_bSplashShown (FALSE),
	m_bInject (FALSE),
	m_nInjectPoints (0), m_nInjectMs (0), m_nInjectStart (0),
	m_bInjectStarted (FALSE),
	m_nLastPoll (0),
	m_nMs (0),
	m_nMsRemainder (0),
	m_bPressed (FALSE),
	m_nGood (0),
	m_nBad (0)
{
	if (m_Settings.nPanelWidth != 320 || m_Settings.nPanelHeight != 240)
	{
		m_Settings.nPanelWidth = 480;			// the only other one known
		m_Settings.nPanelHeight = 320;
	}
	m_nOrient = (m_Settings.bPortrait ? 1 : 0) + (m_Settings.bRotate180 ? 2 : 0);
	m_nWidth = m_Settings.bPortrait ? m_Settings.nPanelHeight : m_Settings.nPanelWidth;
	m_nHeight = m_Settings.bPortrait ? m_Settings.nPanelWidth : m_Settings.nPanelHeight;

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

	memset (m_Chars, 0, sizeof m_Chars);
	for (unsigned y = 0; y < MaxCharRows; y++)
	{
		memset (m_Chars[y], ' ', nColumns <= CHAR_MAX_COLUMNS ? nColumns : CHAR_MAX_COLUMNS);
	}
	m_Pending.Clear ();
	m_Screen.Clear ();
	memset (&m_Status, 0, sizeof m_Status);
	m_RenderedStatus = m_Status;

	const int *pCal = m_Settings.nPanelWidth == 480 ? DefaultCal480 : DefaultCal320;
	for (unsigned i = 0; i < 6; i++)
	{
		m_Cal[i] = pCal[i];
	}
}

CTFTTouchDevice::~CTFTTouchDevice (void)
{
	BacklightOff ();
	s_pInstance = 0;
	delete m_pRender;
	delete [] m_pFrame;
	delete [] m_pWanted;
	delete [] m_pDirtyFrom;
	delete [] m_pDirtyTo;
}

boolean CTFTTouchDevice::Initialize (void)
{
	assert (m_pSPI != 0);

	if (GetColumns () > CHAR_MAX_COLUMNS || m_nWidth > MaxWidth)
	{
		return FALSE;
	}

	unsigned nPixels = m_nWidth * m_nHeight;
	m_pFrame = new u16[nPixels];
	m_pWanted = new u16[nPixels];
	m_pDirtyFrom = new u16[m_nHeight];
	m_pDirtyTo = new u16[m_nHeight];
	if (m_pFrame == 0 || m_pWanted == 0 || m_pDirtyFrom == 0 || m_pDirtyTo == 0)
	{
		return FALSE;
	}
	memset (m_pFrame, 0, nPixels * sizeof (u16));
	memset (m_pDirtyFrom, 0, m_nHeight * sizeof (u16));
	memset (m_pDirtyTo, 0, m_nHeight * sizeof (u16));
	m_pRender = new CUIRender (m_pWanted, m_nWidth, m_nHeight, m_Settings.nTouchIRQPin != 0);
	if (m_pRender == 0)
	{
		return FALSE;
	}
	m_pRender->SetListSwipe (m_Settings.bListSwipe);
	int nTouch = m_pRender->GetTouchSize ();		// about 9 mm
	m_Touch.SetMetrics (nTouch / 4, (int) m_Settings.nSwipePixels > nTouch ? (int) m_Settings.nSwipePixels : nTouch,
			    m_Settings.nLongPressMs, 110);
	m_Touch.SetScreen (&m_Pending);			// the menu's latest, as the touches change it

	LoadCalibration ();

	m_Reset.Write (HIGH);
	CTimer::SimpleMsDelay (10);
	m_Reset.Write (LOW);
	CTimer::SimpleMsDelay (10);
	m_Reset.Write (HIGH);
	CTimer::SimpleMsDelay (150);

	m_pSPI->SetClock (m_Settings.nSPIClockHz);

	const u8 Orient[] = { MadCtl[m_nOrient] };
	if (!m_Settings.bILI9341)
	{
		static const u8 Gamma1[] = { 0x00, 0x03, 0x09, 0x08, 0x16, 0x0A, 0x3F, 0x78, 0x4C, 0x09, 0x0A, 0x08, 0x16, 0x1A, 0x0F };
		static const u8 Gamma2[] = { 0x00, 0x16, 0x19, 0x03, 0x0F, 0x05, 0x32, 0x45, 0x46, 0x04, 0x0E, 0x0D, 0x35, 0x37, 0x0F };
		static const u8 Power1[] = { 0x17, 0x15 };
		static const u8 Power2[] = { 0x41 };
		static const u8 Vcom[] = { 0x00, 0x12, 0x80 };
		static const u8 PixelFormat[] = { 0x66 };		// 18 bits: its SPI mode has no 16 bits
		static const u8 Interface[] = { 0x00 };
		static const u8 FrameRate[] = { 0xA0 };
		static const u8 Inversion[] = { 0x02 };
		static const u8 Function[] = { 0x02, 0x02, 0x3B };
		static const u8 EntryMode[] = { 0xC6 };
		static const u8 Adjust3[] = { 0xA9, 0x51, 0x2C, 0x82 };

		Command (0xE0, Gamma1, sizeof Gamma1);
		Command (0xE1, Gamma2, sizeof Gamma2);
		Command (0xC0, Power1, sizeof Power1);
		Command (0xC1, Power2, sizeof Power2);
		Command (0xC5, Vcom, sizeof Vcom);
		Command (0x36, Orient, sizeof Orient);
		Command (0x3A, PixelFormat, sizeof PixelFormat);
		Command (0xB0, Interface, sizeof Interface);
		Command (0xB1, FrameRate, sizeof FrameRate);
		Command (0xB4, Inversion, sizeof Inversion);
		Command (0xB6, Function, sizeof Function);
		Command (0xB7, EntryMode, sizeof EntryMode);
		Command (0xF7, Adjust3, sizeof Adjust3);
	}
	else						// as Circle's ILI9341 driver (and tonivo-rp)
	{
		static const u8 PowerB[] = { 0x00, 0x83, 0x30 };
		static const u8 PowerSeq[] = { 0x64, 0x03, 0x12, 0x81 };
		static const u8 TimingA[] = { 0x85, 0x01, 0x79 };
		static const u8 PowerA[] = { 0x39, 0x2C, 0x00, 0x34, 0x02 };
		static const u8 Pump[] = { 0x20 };
		static const u8 TimingB[] = { 0x00, 0x00 };
		static const u8 Power1[] = { 0x26 };
		static const u8 Power2[] = { 0x11 };
		static const u8 Vcom1[] = { 0x35, 0x3E };
		static const u8 Vcom2[] = { 0xBE };
		static const u8 PixelFormat[] = { 0x55 };		// 16 bits
		static const u8 FrameRate[] = { 0x00, 0x1B };
		static const u8 Gamma3Off[] = { 0x08 };
		static const u8 GammaCurve[] = { 0x01 };
		static const u8 EntryMode[] = { 0x06 };
		static const u8 Function[] = { 0x0A, 0x82, 0x27, 0x00 };
		static const u8 Interface[] = { 0x00, 0x00, 0x00 };

		Command (0x28);					// display off
		Command (0xCF, PowerB, sizeof PowerB);
		Command (0xED, PowerSeq, sizeof PowerSeq);
		Command (0xE8, TimingA, sizeof TimingA);
		Command (0xCB, PowerA, sizeof PowerA);
		Command (0xF7, Pump, sizeof Pump);
		Command (0xEA, TimingB, sizeof TimingB);
		Command (0xC0, Power1, sizeof Power1);
		Command (0xC1, Power2, sizeof Power2);
		Command (0xC5, Vcom1, sizeof Vcom1);
		Command (0xC7, Vcom2, sizeof Vcom2);
		Command (0x36, Orient, sizeof Orient);
		Command (0x3A, PixelFormat, sizeof PixelFormat);
		Command (0xB1, FrameRate, sizeof FrameRate);
		Command (0xF2, Gamma3Off, sizeof Gamma3Off);
		Command (0x26, GammaCurve, sizeof GammaCurve);
		Command (0xB7, EntryMode, sizeof EntryMode);
		Command (0xB6, Function, sizeof Function);
		Command (0xF6, Interface, sizeof Interface);
	}
	Command (0x11);						// sleep out
	CTimer::SimpleMsDelay (120);
	Command (0x29);						// display on

	SendRect (m_pFrame, 0, 0, m_nWidth, m_nHeight);	// black, as m_pFrame says

	m_bReady = TRUE;
	s_pInstance = this;

	return CCharDevice::Initialize ();
}

void CTFTTouchDevice::SetScreen (const TUIScreen &rScreen)
{
	memcpy (&m_Pending, &rScreen, sizeof m_Pending);
	m_nPendingSerial++;
}

void CTFTTouchDevice::SetStatus (int nWifi, boolean bClock, unsigned nHour, unsigned nMinute)
{
	m_Status.nWifi = nWifi;
	m_Status.bClock = bClock;
	m_Status.nHour = bClock ? nHour : 0;
	m_Status.nMinute = bClock ? nMinute : 0;
}

void CTFTTouchDevice::Update (void)
{
	if (!m_bReady)
	{
		return;
	}

	PollTouch ();
	m_pSPI->SetClock (m_Settings.nSPIClockHz);
	Render ();
	SendNext ();
}

// Shows the splash picture from the card, if there is one of the screen's size (as shown: splash_480x320.raw, else
// splash.raw; RGB565, high byte first). FALSE (and nothing drawn) if there is not. splash.raw is a landscape picture:
// in portrait it has the same number of bytes, so only splash_WxH.raw will do there.
boolean CTFTTouchDevice::ShowSplash (void)
{
	static u8 s_Raw[MaxWidth * 8 * 2];
	char Name[40];
	snprintf (Name, sizeof Name, "SD:/splash_%ux%u.raw", m_nWidth, m_nHeight);
	FIL File;
	boolean bOpen = f_open (&File, Name, FA_READ) == FR_OK;
	if (bOpen && f_size (&File) != (FSIZE_t) m_nWidth * m_nHeight * 2)
	{
		f_close (&File);
		bOpen = FALSE;
	}
	if (!bOpen && (m_nHeight > m_nWidth || f_open (&File, "SD:/splash.raw", FA_READ) != FR_OK))
	{
		return FALSE;
	}
	if (f_size (&File) != (FSIZE_t) m_nWidth * m_nHeight * 2)
	{
		f_close (&File);
		return FALSE;
	}

	for (unsigned nLine = 0; nLine < m_nHeight; nLine += 8)
	{
		UINT nBytes = m_nWidth * 8 * 2, nRead = 0;
		if (f_read (&File, s_Raw, nBytes, &nRead) != FR_OK || nRead != nBytes)
		{
			f_close (&File);
			return nLine > 0;
		}
		u16 *pTo = &m_pFrame[nLine * m_nWidth];
		for (unsigned i = 0; i < m_nWidth * 8; i++)
		{
			pTo[i] = (u16) ((s_Raw[2 * i] << 8) | s_Raw[2 * i + 1]);
		}
		SendRect (m_pFrame, 0, nLine, m_nWidth, 8);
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

	m_pSPI->SetClock (m_Settings.nSPIClockHz);
	if (!m_bSplashShown)				// once, at the first picture: the splash, then the menu
	{
		m_bSplashShown = TRUE;
		if (ShowSplash ())
		{
			if (m_Settings.nBacklightPin != 0)
			{
				m_Backlight.SetMode (GPIOModeOutput);
				m_Backlight.Write (LOW);	// on
			}
			CTimer::SimpleMsDelay (2500);
			m_bRendered = FALSE;		// every line that differs from the splash is sent below
		}
	}

	Render ();
	while (SendNext ())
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

// ---- the character device: its lines are kept, and shown as a message until the menu describes its screens --------

void CTFTTouchDevice::DevClearCursor (void)			// clear display
{
	for (unsigned y = 0; y < MaxCharRows; y++)
	{
		memset (m_Chars[y], ' ', GetColumns ());
		m_Chars[y][GetColumns ()] = '\0';
	}
	m_bCharsChanged = TRUE;
}

void CTFTTouchDevice::DevSetCursor (unsigned nCursorX, unsigned nCursorY)
{
}

void CTFTTouchDevice::DevSetCursorMode (boolean bVisible)
{
}

void CTFTTouchDevice::DevSetChar (unsigned nPosX, unsigned nPosY, char chChar)
{
	if (nPosX < GetColumns () && nPosY < MaxCharRows && m_Chars[nPosY][nPosX] != chChar)
	{
		m_Chars[nPosY][nPosX] = chChar;
		m_bCharsChanged = TRUE;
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

// Sends a rectangle of pSource (a whole picture) and keeps a copy in m_pFrame.
void CTFTTouchDevice::SendRect (const u16 *pSource, unsigned x, unsigned y, unsigned nWidth, unsigned nHeight)
{
	if (nWidth == 0 || nHeight == 0)
	{
		return;
	}
	if (pSource != m_pFrame)
	{
		for (unsigned j = y; j < y + nHeight; j++)
		{
			memcpy (&m_pFrame[j * m_nWidth + x], &pSource[j * m_nWidth + x], nWidth * sizeof (u16));
		}
	}

	SetWindow (x, y, nWidth, nHeight);
	unsigned nBytesPerPixel = m_Settings.bILI9341 ? 2 : 3;
	unsigned nUsed = 0;
	for (unsigned j = y; j < y + nHeight; j++)
	{
		if (nUsed + nWidth * nBytesPerPixel > sizeof s_Buffer)
		{
			m_pSPI->Write (0, s_Buffer, nUsed);
			nUsed = 0;
		}
		const u16 *p = &pSource[j * m_nWidth + x];
		if (nBytesPerPixel == 2)
		{
			for (unsigned i = 0; i < nWidth; i++)
			{
				s_Buffer[nUsed++] = (u8) (p[i] >> 8);
				s_Buffer[nUsed++] = (u8) p[i];
			}
		}
		else
		{
			for (unsigned i = 0; i < nWidth; i++)
			{
				u16 v = p[i];
				s_Buffer[nUsed++] = (u8) ((v >> 11) << 3);
				s_Buffer[nUsed++] = (u8) (((v >> 5) & 63) << 2);
				s_Buffer[nUsed++] = (u8) ((v & 31) << 3);
			}
		}
	}
	m_pSPI->Write (0, s_Buffer, nUsed);
}

void CTFTTouchDevice::Render (void)
{
	TUIStatus Status = m_Status;
	Status.nPressKind = m_Touch.GetPressKind ();
	Status.nPressParam = m_Touch.GetPressParam ();

	unsigned nSerial = m_nPendingSerial;
	if (   m_bRendered && nSerial == m_nRenderedSerial && Status == m_RenderedStatus
	    && (m_bHaveScreen || !m_bCharsChanged))
	{
		return;
	}

	if (nSerial != m_nRenderedSerial)		// (if it changes while copied, it is rendered again next time)
	{
		memcpy (&m_Screen, &m_Pending, sizeof m_Screen);
		m_nRenderedSerial = nSerial;
		m_bHaveScreen = TRUE;
	}
	if (!m_bHaveScreen)				// the characters, as a message
	{
		m_bCharsChanged = FALSE;
		m_Screen.Clear ();
		m_Screen.Kind = TUIScreen::KindText;
		char *Lines[3] = { m_Screen.Title, m_Screen.Value, m_Screen.Sub };	// the first three lines with text
		unsigned nLine = 0;
		for (unsigned y = 0; y < MaxCharRows && nLine < 3; y++)
		{
			char *pTo = Lines[nLine];
			const char *p = m_Chars[y];
			while (*p == ' ')
			{
				p++;
			}
			TUIScreen::Copy (pTo, p, TUIScreen::TextLength);
			for (int i = (int) strlen (pTo) - 1; i >= 0 && pTo[i] == ' '; i--)
			{
				pTo[i] = '\0';
			}
			nLine += *pTo != '\0';
		}
	}

	m_pRender->Render (m_Screen, Status);
	m_Touch.SetLayout (m_pRender->GetLayout ());
	m_RenderedStatus = Status;
	m_bRendered = TRUE;

	for (unsigned y = 0; y < m_nHeight; y++)	// which lines differ, and where
	{
		const u16 *pWant = &m_pWanted[y * m_nWidth], *pHave = &m_pFrame[y * m_nWidth];
		unsigned x0 = 0, x1 = 0;
		if (memcmp (pWant, pHave, m_nWidth * sizeof (u16)) != 0)
		{
			for (x0 = 0; pWant[x0] == pHave[x0]; x0++)
			{
			}
			for (x1 = m_nWidth; pWant[x1 - 1] == pHave[x1 - 1]; x1--)
			{
			}
		}
		m_pDirtyFrom[y] = (u16) x0;
		m_pDirtyTo[y] = (u16) x1;
	}
	m_bInVerify = FALSE;					// a new picture: the repair pass starts again after it
}

boolean CTFTTouchDevice::SendNext (void)
{
	unsigned y = 0, i;
	for (i = 0; i < m_nHeight; i++)
	{
		y = (m_nScanLine + i) % m_nHeight;
		if (m_pDirtyFrom[y] < m_pDirtyTo[y])
		{
			break;
		}
	}
	if (i == m_nHeight)
	{
		if (m_bVerify)					// all changes are on the panel: send everything once more, which
		{						// repairs any pixel a glitch on the SPI link spoilt
			m_bVerify = FALSE;
			m_bInVerify = TRUE;
			for (unsigned j = 0; j < m_nHeight; j++)
			{
				m_pDirtyFrom[j] = 0;
				m_pDirtyTo[j] = (u16) m_nWidth;
			}
			m_nScanLine = 0;
			return SendNext ();
		}
		m_bInVerify = FALSE;
		return FALSE;
	}

	// this line and those under it, while the rectangle stays small
	unsigned x0 = m_pDirtyFrom[y], x1 = m_pDirtyTo[y], n = 1;
	while (y + n < m_nHeight && m_pDirtyFrom[y + n] < m_pDirtyTo[y + n])
	{
		unsigned a = m_pDirtyFrom[y + n] < x0 ? m_pDirtyFrom[y + n] : x0;
		unsigned b = m_pDirtyTo[y + n] > x1 ? m_pDirtyTo[y + n] : x1;
		if ((b - a) * (n + 1) > SEND_PIXELS)
		{
			break;
		}
		x0 = a;
		x1 = b;
		n++;
	}

	SendRect (m_pWanted, x0, y, x1 - x0, n);
	if (!m_bInVerify)
	{
		m_bVerify = TRUE;
	}
	for (unsigned j = y; j < y + n; j++)
	{
		m_pDirtyFrom[j] = m_pDirtyTo[j] = 0;
	}
	m_nScanLine = (y + n) % m_nHeight;
	return TRUE;
}

// ---- touch ---------------------------------------------------------------------------------------------------------

void CTFTTouchDevice::LoadCalibration (void)
{
	FIL File;
	if (f_open (&File, m_Settings.nPanelWidth == 480 ? "SD:/TOUCH480.CAL" : "SD:/TOUCH.CAL", FA_READ) != FR_OK)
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

	// the calibration gives the panel's landscape pixels; the other orientations show the same glass turned
	int W = (int) m_Settings.nPanelWidth, H = (int) m_Settings.nPanelHeight;
	int nX = (int) (((long long) m_Cal[0] * nRawX + (long long) m_Cal[1] * nRawY + m_Cal[2]) >> 16);
	int nY = (int) (((long long) m_Cal[3] * nRawX + (long long) m_Cal[4] * nRawY + m_Cal[5]) >> 16);
	nX = nX < 0 ? 0 : nX >= W ? W - 1 : nX;
	nY = nY < 0 ? 0 : nY >= H ? H - 1 : nY;
	switch (m_nOrient)
	{
	case 1:	*pX = H - 1 - nY;	*pY = nX;		break;	// portrait
	case 2:	*pX = W - 1 - nX;	*pY = H - 1 - nY;	break;	// landscape turned
	case 3:	*pX = nY;		*pY = W - 1 - nX;	break;	// portrait turned
	default: *pX = nX;		*pY = nY;		break;
	}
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
		}
		unsigned nElapsed = m_nMs - m_nInjectStart;
		if (nElapsed < m_nInjectMs)
		{
			int x = m_InjectXY[0], y = m_InjectXY[1];
			if (m_nInjectPoints > 1)	// along the path, each leg taking the same time
			{
				unsigned nLegs = m_nInjectPoints - 1;
				unsigned nPos = nElapsed * nLegs;
				unsigned nLeg = nPos / m_nInjectMs;
				int nPart = (int) (nPos % m_nInjectMs);
				const int *p = &m_InjectXY[2 * nLeg];
				x = p[0] + (p[2] - p[0]) * nPart / (int) m_nInjectMs;
				y = p[1] + (p[3] - p[1]) * nPart / (int) m_nInjectMs;
			}
			m_Touch.Update (true, x, y, m_nMs);
			return;
		}
		m_bInject = FALSE;
		m_bPressed = FALSE;
		m_nGood = m_nBad = 0;
		m_Touch.Update (false, 0, 0, m_nMs);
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
			m_History[0] = m_History[1] = m_History[2] = x;
			m_HistoryY[0] = m_HistoryY[1] = m_HistoryY[2] = y;
		}

		// median of the last three positions: one wild reading does not become a drag
		m_History[0] = m_History[1];
		m_History[1] = m_History[2];
		m_History[2] = x;
		m_HistoryY[0] = m_HistoryY[1];
		m_HistoryY[1] = m_HistoryY[2];
		m_HistoryY[2] = y;
		unsigned LastX[3] = { (unsigned) m_History[0], (unsigned) m_History[1], (unsigned) m_History[2] };
		unsigned LastY[3] = { (unsigned) m_HistoryY[0], (unsigned) m_HistoryY[1], (unsigned) m_HistoryY[2] };
		m_Touch.Update (true, (int) Median (LastX, 3), (int) Median (LastY, 3), m_nMs);
		return;
	}

	m_nGood = 0;
	if (m_bPressed)
	{
		// The pen line going high is a lift (it counts double: five readings, 40 ms), but a shorter break is the
		// resistive panel losing contact, which must not make one press two. A reading too weak while the pen line
		// is still low is often just a moment of less pressure.
		m_nBad += bPen ? 1 : 2;
		if (m_nBad < TOUCH_UP_READS)
		{
			return;
		}
		m_bPressed = FALSE;
	}
	m_Touch.Update (false, 0, 0, m_nMs);
}
