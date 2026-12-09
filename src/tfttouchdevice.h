//
// tfttouchdevice.h
//
// Character display on the Tonivo hardware's MSP4021 module (4.0 inch ILI9488, 480 x 320, landscape, SPI0 CE0) with
// its XPT2046 touch controller (SPI0 CE1). The menu is drawn as large characters in the upper part; the bottom strip
// is the touch panel that stands in for the rotary encoder (see swipegesture.h).
//
// All SPI traffic happens in Initialize(), Update() and Flush(), which must be called from one core only. Writing
// characters only stores them. Update() draws at most one small piece, so MIDI handling is never held up for long.
//
#ifndef _tfttouchdevice_h
#define _tfttouchdevice_h

#include <display/chardevice.h>
#include <circle/spimaster.h>
#include <circle/gpiopin.h>
#include <circle/chargenerator.h>
#include <circle/types.h>
#include "swipegesture.h"

class CTFTTouchDevice : public CCharDevice
{
public:
	static const unsigned Width = 480;
	static const unsigned Height = 320;
	static const unsigned StripTop = 256;	// the touch strip: from here to the bottom

	struct TSettings
	{
		unsigned nDCPin;
		unsigned nResetPin;
		unsigned nBacklightPin;		// low = on (drives a PNP); 0 = not switched
		unsigned nTouchIRQPin;		// low while touched; 0 = no touch
		unsigned nSPIClockHz;
		bool bRotate180;
		unsigned nSwipePixels;
		unsigned nRepeatPixels;
		unsigned nLongPressMs;
		unsigned nDoubleTapMs;
	};

public:
	CTFTTouchDevice (CSPIMaster *pSPI, const TSettings &rSettings, unsigned nColumns, unsigned nRows,
			 CSwipeGesture::THandler *pHandler, void *pParam);
	~CTFTTouchDevice (void);

	// the picture last sent to the panel, for screenshots (the panel cannot be read back): nCount lines from line nFirst,
	// RGB565, high byte first, Width pixels each. Null until the display has started.
	static boolean GetLines (unsigned nFirst, unsigned nCount, u8 *pOut);

	// A touch that did not come from the panel, for testing over WiFi: a finger down at (x, y), moving nDx pixels
	// sideways over nMs milliseconds, then lifted. FALSE if the display has not started or one is still running.
	static boolean InjectTouch (int x, int y, int nDx, unsigned nMs);

	boolean Initialize (void);	// about 350 ms; the screen stays dark until the first Flush()

	void Update (void);		// call often: reads the touch panel and draws one changed piece
	void Flush (void);		// draws everything that changed, then switches the backlight on
	void BacklightOff (void);

private:
	struct TColor
	{
		u8 r, g, b;
	};

	virtual void DevClearCursor (void) override;
	virtual void DevSetCursor (unsigned nCursorX, unsigned nCursorY) override;
	virtual void DevSetCursorMode (boolean bVisible) override;
	virtual void DevSetChar (unsigned nPosX, unsigned nPosY, char chChar) override;
	virtual void DevUpdateDisplay (void) override;

	void Command (u8 uchCommand, const u8 *pData = 0, unsigned nLength = 0);
	void SetWindow (unsigned x, unsigned y, unsigned nWidth, unsigned nHeight);
	void Fill (unsigned x, unsigned y, unsigned nWidth, unsigned nHeight, const TColor &rColor);
	void DrawChar (unsigned x, unsigned y, char chChar, unsigned nScaleX, unsigned nScaleY,
		       const TColor &rFore, const TColor &rBack, bool bUnderline);
	void DrawText (unsigned x, unsigned y, const char *pText, unsigned nScaleX, unsigned nScaleY,
		       const TColor &rFore, const TColor &rBack);
	void DrawStrip (void);
	boolean DrawNext (void);	// one changed piece; FALSE if nothing is left to draw

	void LoadCalibration (void);
	unsigned Convert (u8 uchCommand);
	boolean Sample (int *pX, int *pY);	// one reading in screen pixels
	void PollTouch (void);

private:
	CSPIMaster *m_pSPI;
	TSettings m_Settings;

	CGPIOPin m_DC;
	CGPIOPin m_Reset;
	CGPIOPin m_Backlight;
	CGPIOPin m_TouchIRQ;
	boolean m_bReady;

	CCharGenerator m_Font;
	unsigned m_nScaleX, m_nScaleY;
	unsigned m_nOriginX, m_nOriginY;

	u16 m_Wanted[CHAR_MAX_ROWS][CHAR_MAX_COLUMNS];	// character | CursorFlag
	u16 m_Drawn[CHAR_MAX_ROWS][CHAR_MAX_COLUMNS];
	unsigned m_nCursorX, m_nCursorY;
	boolean m_bCursorOn;
	unsigned m_nScan;
	int m_nDrawnState;		// the strip's highlight as drawn

	CSwipeGesture m_Gesture;	// touches that start in the bottom strip: swipes only (and hold-then-swipe)
	CSwipeGesture m_TopGesture;	// touches above the strip: tap, double tap, hold; never a swipe
	boolean ShowSplash (void);	// SD:/splash.raw, if it is there: RGB565, Width x Height, high byte first

	static CTFTTouchDevice *s_pInstance;
	boolean m_bSplashShown;
	volatile boolean m_bInject;
	int m_nInjectX, m_nInjectY, m_nInjectDx;
	unsigned m_nInjectMs, m_nInjectStart;
	boolean m_bInjectStarted;
	int m_Cal[6];
	unsigned m_nLastPoll;
	unsigned m_nMs, m_nMsRemainder;
	boolean m_bPressed;
	boolean m_bInStrip;
	unsigned m_nGood, m_nBad;
	int m_History[3];
};

#endif
