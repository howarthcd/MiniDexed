//
// tfttouchdevice.h
//
// The screen of the Tonivo hardware: an SPI TFT with an XPT2046 touch controller (SPI0 CE0 and CE1). Two panels are
// known: the MSP4021 (4.0 inch ILI9488, 480 x 320) and the MSP2807 (2.8 inch ILI9341, 320 x 240); either can be used in
// landscape or portrait, and turned 180 degrees. The menu is drawn by CUIRender (uirender.h) from the parts the menu
// describes (SetScreen); touches go to the controls drawn there (CTouchUI, touchui.h) and become the menu's events.
//
// The device is still a character device (CCharDevice), so the menu's text output keeps working; the characters are
// only shown, as a message, until the first SetScreen().
//
// All SPI traffic happens in Initialize(), Update() and Flush(), which must be called from one core only. Update()
// sends at most one small piece of what changed (dirty rectangles against a copy of what the panel shows), so MIDI
// handling is never held up for long.
//
#ifndef _tfttouchdevice_h
#define _tfttouchdevice_h

#include <display/chardevice.h>
#include <circle/spimaster.h>
#include <circle/gpiopin.h>
#include <circle/types.h>
#include "swipegesture.h"
#include "touchui.h"
#include "uiscreen.h"

class CUIRender;

class CTFTTouchDevice : public CCharDevice
{
public:
	struct TSettings
	{
		unsigned nDCPin;
		unsigned nResetPin;
		unsigned nBacklightPin;		// low = on (drives a PNP); 0 = not switched
		unsigned nTouchIRQPin;		// low while touched; 0 = no touch
		unsigned nSPIClockHz;
		bool bILI9341;			// else ILI9488
		unsigned nPanelWidth;		// the panel's size in landscape: 480 x 320 or 320 x 240
		unsigned nPanelHeight;
		bool bPortrait;
		bool bRotate180;
		bool bListSwipe;		// a long list's column: the swipe scroller, else up / down buttons
		unsigned nSwipePixels;		// a sideways swipe on the voice's name: pixels per step (at least the touch size)
		unsigned nRepeatPixels;		// (not used)
		unsigned nLongPressMs;		// a held button starts repeating
		unsigned nDoubleTapMs;		// (not used)
	};

public:
	CTFTTouchDevice (CSPIMaster *pSPI, const TSettings &rSettings, unsigned nColumns, unsigned nRows,
			 CSwipeGesture::THandler *pHandler, void *pParam);
	~CTFTTouchDevice (void);

	// the size as shown (portrait: taller than wide); 0 until the display has started
	static unsigned GetWidth (void);
	static unsigned GetHeight (void);

	// the picture last sent to the panel, for screenshots (the panel cannot be read back): nCount lines from line nFirst,
	// RGB565, high byte first, GetWidth() pixels each. FALSE until the display has started.
	static boolean GetLines (unsigned nFirst, unsigned nCount, u8 *pOut);

	// A touch that did not come from the panel, for testing over WiFi: a finger down at (x, y) in screen pixels as shown
	// (after the orientation), moving by (nDx, nDy) over nMs milliseconds, then lifted. FALSE if the display has not
	// started or one is still running.
	static boolean InjectTouch (int x, int y, int nDx, int nDy, unsigned nMs);
	// the same along a path: nPoints (x, y) pairs, the finger moving from one to the next in equal times over nMs
	static const unsigned MaxInjectPoints = 16;
	static boolean InjectPath (const int *pXY, unsigned nPoints, unsigned nMs);

	boolean Initialize (void);	// about 350 ms; the screen stays dark until the first Flush()

	void SetScreen (const TUIScreen &rScreen);	// what to show (copied; may be called from an interrupt)
	void SetStatus (int nWifi, boolean bClock, unsigned nHour, unsigned nMinute);	// see TUIStatus

	void Update (void);		// call often: reads the touch panel and sends one changed piece
	void Flush (void);		// sends everything that changed, then switches the backlight on
	void BacklightOff (void);

private:
	virtual void DevClearCursor (void) override;
	virtual void DevSetCursor (unsigned nCursorX, unsigned nCursorY) override;
	virtual void DevSetCursorMode (boolean bVisible) override;
	virtual void DevSetChar (unsigned nPosX, unsigned nPosY, char chChar) override;
	virtual void DevUpdateDisplay (void) override;

	void Command (u8 uchCommand, const u8 *pData = 0, unsigned nLength = 0);
	void SetWindow (unsigned x, unsigned y, unsigned nWidth, unsigned nHeight);
	void SendRect (const u16 *pSource, unsigned x, unsigned y, unsigned nWidth, unsigned nHeight);
	boolean ShowSplash (void);

	void Render (void);		// the wanted picture, and which lines differ from what the panel shows
	boolean SendNext (void);	// one changed piece; FALSE if nothing is left to send

	void LoadCalibration (void);
	unsigned Convert (u8 uchCommand);
	boolean Sample (int *pX, int *pY);	// one reading in screen pixels as shown
	void PollTouch (void);

private:
	CSPIMaster *m_pSPI;
	TSettings m_Settings;
	unsigned m_nWidth, m_nHeight;	// as shown
	unsigned m_nOrient;		// 0 landscape, 1 portrait, 2 and 3 the same turned 180 degrees

	CGPIOPin m_DC;
	CGPIOPin m_Reset;
	CGPIOPin m_Backlight;
	CGPIOPin m_TouchIRQ;
	boolean m_bReady;

	u16 *m_pFrame;			// what the panel shows (also for screenshots)
	u16 *m_pWanted;			// what it should show
	u16 *m_pDirtyFrom;		// per line: the first and one past the last column that differ (equal: clean)
	u16 *m_pDirtyTo;
	unsigned m_nScanLine;
	CUIRender *m_pRender;

	TUIScreen m_Pending;		// from SetScreen ()
	volatile unsigned m_nPendingSerial;
	TUIScreen m_Screen;		// as rendered
	unsigned m_nRenderedSerial;
	boolean m_bHaveScreen;
	TUIStatus m_Status;		// WiFi and clock from SetStatus (); what is pressed from m_Touch
	TUIStatus m_RenderedStatus;
	boolean m_bRendered;

	static const unsigned MaxCharRows = 8;
	char m_Chars[MaxCharRows][CHAR_MAX_COLUMNS + 1];	// the character device's lines (until SetScreen)
	volatile boolean m_bCharsChanged;

	CTouchUI m_Touch;		// touches on the controls shown

	boolean m_bVerify;		// a change was sent: send the whole picture once more when it is done
	boolean m_bInVerify;
	static CTFTTouchDevice *s_pInstance;
	boolean m_bSplashShown;
	volatile boolean m_bInject;
	int m_InjectXY[2 * MaxInjectPoints];
	unsigned m_nInjectPoints;
	unsigned m_nInjectMs, m_nInjectStart;
	boolean m_bInjectStarted;
	int m_Cal[6];			// raw to landscape pixels, as tonivo-rp's calibration
	unsigned m_nLastPoll;
	unsigned m_nMs, m_nMsRemainder;
	boolean m_bPressed;
	unsigned m_nGood, m_nBad;
	int m_History[3], m_HistoryY[3];
};

#endif
