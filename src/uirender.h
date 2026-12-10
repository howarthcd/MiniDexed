//
// uirender.h
//
// Draws a menu screen (uiscreen.h) into an RGB565 picture of any size: the layout follows the width and height
// (landscape or portrait, 480 x 320 down to 240 x 320). No hardware here: the TFT device sends the picture to the
// panel, and test/ui_preview.cpp writes it to PNG files on a PC.
//
// Layout: a header (back and home buttons, breadcrumb, tone generator badge, clock, WiFi symbol), then the content: a list
// with a scroller, a value with its bar or choices and - / + buttons, the voice with previous / next, or a message.
// With touch, every control is at least about 9 mm (48 px at 320, 40 px at 240) and is listed in GetLayout () for
// CTouchUI (touchui.h); what the finger is on (TUIStatus) is drawn pressed.
//
#ifndef _uirender_h
#define _uirender_h

#include <stdint.h>
#include "uiscreen.h"
#include "uifonts.h"

class CUIRender
{
public:
	CUIRender (uint16_t *pFrame, unsigned nWidth, unsigned nHeight, bool bTouch = true);	// no touch: no buttons

	const TUILayout &GetLayout (void) const { return m_Layout; }	// the touch zones of the last Render ()
	int GetTouchSize (void) const { return m_nTouch; }		// the smallest touch target in pixels

	void Render (const TUIScreen &rScreen, const TUIStatus &rStatus);

	// a long list's right-hand column: up and down buttons (the default), or the swipe scroller
	void SetListSwipe (bool bSwipe) { m_bListSwipe = bSwipe; }

	static uint16_t Rgb (unsigned nRGB);				// 0xRRGGBB to RGB565

private:
	struct TRect { int x, y, w, h; };

	const TUIFont *Font (unsigned nWeight, unsigned nSize) const;	// the largest one up to nSize
	int TextWidth (const char *pText, const TUIFont *pFont, int nSpacing = 0) const;
	// draws text with its baseline at y; stops before xMax (ends with an ellipsis then); returns the pen's end
	int Text (int x, int y, const char *pText, const TUIFont *pFont, uint16_t usColor, int nSpacing = 0,
		  int xMax = 100000);
	void TextCentred (int xCentre, int y, const char *pText, const TUIFont *pFont, uint16_t usColor, int nSpacing = 0);
	// the largest size (of nWeight, nMax down to nMin) that fits nWidth
	const TUIFont *FitFont (const char *pText, unsigned nWeight, unsigned nMax, unsigned nMin, int nWidth) const;
	const TUIFont *StableFont (const char *pText, unsigned nWeight, unsigned nMax, unsigned nMin, int nWidth) const;

	void Fill (int x, int y, int w, int h, uint16_t usColor);
	void RoundRect (int x, int y, int w, int h, int r, uint16_t usColor);
	void Blend (int x, int y, unsigned nAlpha256, uint16_t usColor);
	void Disc (float cx, float cy, float r, uint16_t usColor);
	void Chevron (int cx, int cy, int nSize, bool bRight, float fThick, uint16_t usColor);
	void Line (float x0, float y0, float x1, float y1, float fThick, uint16_t usColor);
	void House (int cx, int cy, int nSize, float fThick, uint16_t usColor);
	void Wifi (int x, int y, int nSize, int nState);
	// a button's face; returns the colour for what is drawn on it
	uint16_t Button (int x, int y, int w, int h, bool bPressed, bool bEnabled);

	void Header (const TUIScreen &rScreen, const TUIStatus &rStatus);
	void List (const TUIScreen &rScreen, const TUIStatus &rStatus, const TRect &rArea);
	void Value (const TUIScreen &rScreen, const TUIStatus &rStatus, const TRect &rArea);
	void Voice (const TUIScreen &rScreen, const TUIStatus &rStatus, const TRect &rArea);
	void Message (const TUIScreen &rScreen, const TRect &rArea);
	void ListButtons (const TUIScreen &rScreen, const TUIStatus &rStatus, const TRect &rColumn);
	void Bar (const TUIScreen &rScreen, const TUIStatus &rStatus, int x, int y, int w);
	void ValueButtons (const TUIScreen &rScreen, const TUIStatus &rStatus, int y, int h);

	int S (int n) const { return (n * m_nScale256 + 128) >> 8; }	// a size at 320 px scaled to this panel

private:
	uint16_t *m_pFrame;
	int m_nWidth, m_nHeight;
	bool m_bPortrait;
	bool m_bTouch;
	bool m_bListSwipe;			// the list's column is the swipe scroller, not buttons
	bool m_bSmall;				// the short side is under 320 px
	int m_nScale256;			// short side / 320, times 256
	int m_nHeaderH;
	int m_nRowH;				// the header's buttons (in portrait the breadcrumb has a line of its own under them)
	int m_nTouch;				// the smallest touch target
	TUILayout m_Layout;
};

#endif
