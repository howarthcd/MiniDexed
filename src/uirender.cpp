//
// uirender.cpp
//
// See uirender.h. Sizes are given for a panel whose short side is 320 px and scaled with S(); fonts come in a few sizes
// (uifonts.h), so a size picks the largest font up to it.
//
#include "uirender.h"
#include <math.h>
#include <stdio.h>

// the theme: dark, one accent colour
// The DX7's colours: a warm black case, brown-grey panels, teal buttons, a red LED and a grey LCD.
#define COL_BG		0x120E0D
#define COL_HEADER	0x261C1A
#define COL_PRESS	0x1E4C50	// a row under the finger
#define COL_LINE	0x4A3A36
#define COL_SEL		0x382C29
#define COL_TRACK	0x3A2F2C
#define COL_TEXT	0xF0EAE6
#define COL_TEXT2	0xB3A7A1
#define COL_DIM		0x7B6D68
#define COL_FAINT	0x4A3E3A
#define COL_ACCENT	0x2EBEC8	// the teal buttons
#define COL_ON_ACCENT	0x06181A
#define COL_HOLD	0xE8A05A	// the orange button
#define COL_LED		0xFF4636	// the red LED display
#define COL_LCD		0x959F92	// the grey LCD
#define COL_LCD_TEXT	0x1C241E

#define MEDIUM		0
#define SEMIBOLD	1

#define CH_RQUO		"\x7F"		// the glyphs after 0x7E (see uifonts.h)
#define CH_ELLIPSIS	"\x80"
#define CH_DOT		"\x81"

uint16_t CUIRender::Rgb (unsigned nRGB)
{
	unsigned r = (nRGB >> 16) & 0xFF, g = (nRGB >> 8) & 0xFF, b = nRGB & 0xFF;
	return (uint16_t) (((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

CUIRender::CUIRender (uint16_t *pFrame, unsigned nWidth, unsigned nHeight, bool bTouch)
:	m_pFrame (pFrame),
	m_nWidth ((int) nWidth),
	m_nHeight ((int) nHeight),
	m_bTouch (bTouch),
	m_bListSwipe (false)
{
	int nShort = m_nWidth < m_nHeight ? m_nWidth : m_nHeight;
	m_bPortrait = m_nHeight > m_nWidth;
	m_bSmall = nShort < 300;
	m_nScale256 = nShort * 256 / 320;

	m_nTouch = S (48) > 40 ? S (48) : 40;		// about 9 mm on either panel (both have about 5.6 px a mm)
	m_nRowH = m_bTouch ? m_nTouch : S (40);
	m_nHeaderH = m_nRowH + (m_bTouch && m_bPortrait ? 40 : 0);	// a second line, tall enough to touch
	m_Layout.Clear ();
}

// ---- primitives ----------------------------------------------------------------------------------------------------

const TUIFont *CUIRender::Font (unsigned nWeight, unsigned nSize) const
{
	const TUIFont *pBest = 0;
	for (unsigned i = 0; i < UI_FONTS; i++)
	{
		const TUIFont *p = g_UIFonts[i];
		if (p->Weight != nWeight)
		{
			continue;
		}
		if (pBest == 0 || (p->Size <= nSize && p->Size > pBest->Size) || (pBest->Size > nSize && p->Size < pBest->Size))
		{
			pBest = p;
		}
	}
	return pBest;
}

static unsigned GlyphIndex (char c)
{
	unsigned n = (unsigned char) c;
	return n >= 0x20 && n < 0x20 + UI_GLYPHS ? n - 0x20 : '?' - 0x20;
}

int CUIRender::TextWidth (const char *pText, const TUIFont *pFont, int nSpacing) const
{
	int n16 = 0;
	for (const char *p = pText; *p != '\0'; p++)
	{
		n16 += pFont->pGlyphs[GlyphIndex (*p)].Advance16 + (p[1] != '\0' ? nSpacing * 16 : 0);
	}
	return (n16 + 8) >> 4;
}

void CUIRender::Blend (int x, int y, unsigned nAlpha256, uint16_t usColor)
{
	if (x < 0 || y < 0 || x >= m_nWidth || y >= m_nHeight || nAlpha256 == 0)
	{
		return;
	}
	uint16_t *p = &m_pFrame[y * m_nWidth + x];
	if (nAlpha256 >= 256)
	{
		*p = usColor;
		return;
	}
	int dr = *p >> 11, dg = (*p >> 5) & 63, db = *p & 31;
	int sr = usColor >> 11, sg = (usColor >> 5) & 63, sb = usColor & 31;
	int a = (int) nAlpha256;
	dr += ((sr - dr) * a + 128) >> 8;
	dg += ((sg - dg) * a + 128) >> 8;
	db += ((sb - db) * a + 128) >> 8;
	*p = (uint16_t) ((dr << 11) | (dg << 5) | db);
}

int CUIRender::Text (int x, int y, const char *pText, const TUIFont *pFont, uint16_t usColor, int nSpacing, int xMax)
{
	bool bClip = x + TextWidth (pText, pFont, nSpacing) > xMax;
	int nEllipsis = bClip ? TextWidth (CH_ELLIPSIS, pFont) : 0;
	int n16 = x * 16;
	for (const char *p = pText; *p != '\0'; p++)
	{
		const TUIGlyph &G = pFont->pGlyphs[GlyphIndex (*p)];
		if (bClip && ((n16 + G.Advance16 + 8) >> 4) + nEllipsis > xMax)
		{
			if (p[0] != CH_ELLIPSIS[0])
			{
				Text ((n16 + 8) >> 4, y, CH_ELLIPSIS, pFont, usColor);
				n16 += nEllipsis * 16;
			}
			break;
		}
		int gx = ((n16 + 8) >> 4) + G.X0, gy = y + G.Y0;
		unsigned nStride = (G.W + 1u) / 2;
		const uint8_t *pRow = pFont->pData + G.Offset;
		for (unsigned r = 0; r < G.H; r++, pRow += nStride)
		{
			for (unsigned c = 0; c < G.W; c++)
			{
				unsigned v = (pRow[c / 2] >> ((c & 1) ? 0 : 4)) & 15;
				if (v != 0)
				{
					Blend (gx + (int) c, gy + (int) r, (v * 273) >> 4, usColor);
				}
			}
		}
		n16 += G.Advance16 + nSpacing * 16;
	}
	return (n16 + 8) >> 4;
}

void CUIRender::TextCentred (int xCentre, int y, const char *pText, const TUIFont *pFont, uint16_t usColor, int nSpacing)
{
	Text (xCentre - TextWidth (pText, pFont, nSpacing) / 2, y, pText, pFont, usColor, nSpacing);
}

// The same size for every value of a kind (sized for ten wide letters); smaller only for a text wider than that.
const TUIFont *CUIRender::StableFont (const char *pText, unsigned nWeight, unsigned nMax, unsigned nMin, int nWidth) const
{
	const TUIFont *pFont = FitFont ("MMMMMMMMMM", nWeight, nMax, nMin, nWidth);
	return TextWidth (pText, pFont) > nWidth ? FitFont (pText, nWeight, pFont->Size, nMin, nWidth) : pFont;
}

const TUIFont *CUIRender::FitFont (const char *pText, unsigned nWeight, unsigned nMax, unsigned nMin, int nWidth) const
{
	const TUIFont *pFont = Font (nWeight, nMax);
	while (pFont->Size > nMin && TextWidth (pText, pFont) > nWidth)
	{
		const TUIFont *pSmaller = Font (nWeight, pFont->Size - 1);
		if (pSmaller == pFont)
		{
			break;
		}
		pFont = pSmaller;
	}
	return pFont;
}

void CUIRender::Fill (int x, int y, int w, int h, uint16_t usColor)
{
	int x1 = x + w, y1 = y + h;
	x = x < 0 ? 0 : x;
	y = y < 0 ? 0 : y;
	x1 = x1 > m_nWidth ? m_nWidth : x1;
	y1 = y1 > m_nHeight ? m_nHeight : y1;
	for (int j = y; j < y1; j++)
	{
		uint16_t *p = &m_pFrame[j * m_nWidth];
		for (int i = x; i < x1; i++)
		{
			p[i] = usColor;
		}
	}
}

static unsigned Coverage (float f)		// 0..1 to 0..256
{
	return f <= 0.0f ? 0 : f >= 1.0f ? 256 : (unsigned) (f * 256.0f);
}

void CUIRender::RoundRect (int x, int y, int w, int h, int r, uint16_t usColor)
{
	if (r * 2 > h)
	{
		r = h / 2;
	}
	if (r * 2 > w)
	{
		r = w / 2;
	}
	for (int j = 0; j < h; j++)
	{
		float fy = (float) j + 0.5f;
		float dy = fy < r ? r - fy : fy > h - r ? fy - (h - r) : 0.0f;
		for (int i = 0; i < w; i++)
		{
			float fx = (float) i + 0.5f;
			float dx = fx < r ? r - fx : fx > w - r ? fx - (w - r) : 0.0f;
			if (dx > 0.0f && dy > 0.0f)
			{
				Blend (x + i, y + j, Coverage ((float) r - sqrtf (dx * dx + dy * dy) + 0.5f), usColor);
			}
			else
			{
				Blend (x + i, y + j, 256, usColor);
			}
		}
	}
}

void CUIRender::Disc (float cx, float cy, float r, uint16_t usColor)
{
	for (int j = (int) (cy - r - 1); j <= (int) (cy + r + 1); j++)
	{
		for (int i = (int) (cx - r - 1); i <= (int) (cx + r + 1); i++)
		{
			float dx = i + 0.5f - cx, dy = j + 0.5f - cy;
			Blend (i, j, Coverage (r - sqrtf (dx * dx + dy * dy) + 0.5f), usColor);
		}
	}
}

static float SegmentDistance (float px, float py, float ax, float ay, float bx, float by)
{
	float vx = bx - ax, vy = by - ay, wx = px - ax, wy = py - ay;
	float t = (vx * wx + vy * wy) / (vx * vx + vy * vy);
	t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
	float dx = wx - t * vx, dy = wy - t * vy;
	return sqrtf (dx * dx + dy * dy);
}

// An angle bracket nSize tall, pointing right or left, centred at (cx, cy).
void CUIRender::Chevron (int cx, int cy, int nSize, bool bRight, float fThick, uint16_t usColor)
{
	float a = nSize / 2.0f, b = nSize / 4.0f;
	float tipX = cx + (bRight ? b : -b), endX = cx + (bRight ? -b : b);
	int nPad = (int) fThick + 2;
	for (int j = cy - (int) a - nPad; j <= cy + (int) a + nPad; j++)
	{
		for (int i = cx - (int) b - nPad; i <= cx + (int) b + nPad; i++)
		{
			float px = i + 0.5f, py = j + 0.5f;
			float d1 = SegmentDistance (px, py, endX, cy - a, tipX, (float) cy);
			float d2 = SegmentDistance (px, py, tipX, (float) cy, endX, cy + a);
			float d = d1 < d2 ? d1 : d2;
			Blend (i, j, Coverage (fThick / 2.0f - d + 0.5f), usColor);
		}
	}
}

// The WiFi symbol in an nSize square with its top left at (x, y): a dot and three arcs in a 90 degree cone.
void CUIRender::Wifi (int x, int y, int nSize, int nState)
{
	uint16_t usOn = Rgb (COL_TEXT2), usOff = Rgb (COL_FAINT);
	float cx = x + nSize / 2.0f, cy = y + nSize * 0.86f;
	float fStep = nSize * 0.27f, fThick = nSize * 0.13f;
	if (fThick < 1.6f)
	{
		fThick = 1.6f;
	}
	for (int j = y; j < y + nSize; j++)
	{
		for (int i = x; i < x + nSize; i++)
		{
			float dx = i + 0.5f - cx, dy = j + 0.5f - cy;
			float d = sqrtf (dx * dx + dy * dy);
			if (d < fStep * 0.55f)
			{
				continue;			// the dot is drawn below
			}
			float fCone = 0.5f - (fabsf (dx) + dy) * 0.7071f;	// inside the upward 90 degree cone: > 0
			for (int k = 1; k <= 3; k++)
			{
				float fCov = fThick / 2.0f - fabsf (d - k * fStep) + 0.5f;
				if (fCov > 0.0f)
				{
					fCov = fCone < fCov ? fCone : fCov;
					bool bLit = nState == TUIStatus::WifiUp || (nState == TUIStatus::WifiJoining && k == 1);
					Blend (i, j, Coverage (fCov), bLit ? usOn : usOff);
				}
			}
		}
	}
	Disc (cx, cy - fThick * 0.2f, fThick * 0.85f, nState == TUIStatus::WifiNone ? usOff : usOn);
}

// A line with round ends.
void CUIRender::Line (float x0, float y0, float x1, float y1, float fThick, uint16_t usColor)
{
	int xa = (int) floorf (fminf (x0, x1) - fThick), xb = (int) ceilf (fmaxf (x0, x1) + fThick);
	int ya = (int) floorf (fminf (y0, y1) - fThick), yb = (int) ceilf (fmaxf (y0, y1) + fThick);
	for (int j = ya; j <= yb; j++)
	{
		for (int i = xa; i <= xb; i++)
		{
			float d = SegmentDistance (i + 0.5f, j + 0.5f, x0, y0, x1, y1);
			Blend (i, j, Coverage (fThick / 2.0f - d + 0.5f), usColor);
		}
	}
}

// The home symbol, nSize tall, centred at (cx, cy).
void CUIRender::House (int cx, int cy, int nSize, float fThick, uint16_t usColor)
{
	float a = nSize / 2.0f, w = a * 0.72f;
	float yRoof = cy - a, yEave = cy - a * 0.12f, yFloor = cy + a * 0.92f;
	Line (cx - a, yEave + a * 0.12f, (float) cx, yRoof, fThick, usColor);
	Line ((float) cx, yRoof, cx + a, yEave + a * 0.12f, fThick, usColor);
	Line (cx - w, yEave, cx - w, yFloor, fThick, usColor);
	Line (cx - w, yFloor, cx + w, yFloor, fThick, usColor);
	Line (cx + w, yFloor, cx + w, yEave, fThick, usColor);
}

uint16_t CUIRender::Button (int x, int y, int w, int h, bool bPressed, bool bEnabled)
{
	RoundRect (x, y, w, h, S (10), Rgb (bPressed ? COL_ACCENT : COL_SEL));
	return Rgb (bPressed ? COL_ON_ACCENT : bEnabled ? COL_TEXT : COL_FAINT);
}

// ---- the parts -----------------------------------------------------------------------------------------------------

void CUIRender::Header (const TUIScreen &rScreen, const TUIStatus &rStatus)
{
	int h = m_nRowH, nPad = S (14), nGap = S (12);
	bool bTwoLines = m_nHeaderH > m_nRowH;
	Fill (0, 0, m_nWidth, m_nHeaderH, Rgb (COL_HEADER));
	Fill (0, m_nHeaderH - 1, m_nWidth, 1, Rgb (COL_LINE));

	const TUIFont *pCrumb = Font (MEDIUM, m_bSmall ? 14 : 18);
	const TUIFont *pCrumbLast = Font (SEMIBOLD, m_bSmall ? 14 : 18);
	int yBase = (h + pCrumb->Ascent) / 2;
	int xLeft = nPad;
	int xRight = m_nWidth - nPad;
	float fThick = S (3) * 0.8f + 0.7f;

	// Back (used most: wider, brighter) at the far left, then a dead gap, then Home; nothing lies between them. The
	// TG badge, clock and WiFi symbol stay at the right; the breadcrumb (one-line header) starts a gap after Home.
	int nButtonGap = m_bSmall ? 20 : 28;
	int xHomeEnd = 0;			// the right edge of Home's zone: the badge keeps a gap from it
	if (m_bTouch)
	{
		int T = m_nTouch, m = S (4);
		int wBack = m_bSmall ? T * 5 / 4 : T * 3 / 2;
		int xHome = wBack + nButtonGap;
		bool bBack = rScreen.bBack, bHome = rScreen.bHome;
		uint16_t usBack = Rgb (bBack ? COL_TEXT : COL_FAINT), usHome = Rgb (bHome ? COL_TEXT2 : COL_FAINT);
		if (bBack)
		{
			usBack = Button (m, m, wBack - 2 * m, h - 2 * m, rStatus.Pressed (ZoneBack), true);
			m_Layout.Add (ZoneBack, 0, 0, wBack, h);
		}
		Chevron (wBack / 2 - S (2), h / 2, S (20), false, fThick * 1.15f, usBack);
		if (bHome)
		{
			bool bPressed = rStatus.Pressed (ZoneHome);
			RoundRect (xHome + m, m, T - 2 * m, h - 2 * m, S (10), Rgb (bPressed ? COL_ACCENT : COL_LINE));
			if (!bPressed)			// an outline: a button, but quieter than Back
			{
				RoundRect (xHome + m + 1, m + 1, T - 2 * m - 2, h - 2 * m - 2, S (10) - 1, Rgb (COL_HEADER));
			}
			usHome = Rgb (bPressed ? COL_ON_ACCENT : COL_TEXT2);
			m_Layout.Add (ZoneHome, xHome, 0, T, h);
		}
		House (xHome + T / 2, h / 2, S (22), fThick * 1.05f, usHome);
		xHomeEnd = xHome + T;
		xLeft = xHomeEnd + nButtonGap;
	}

	// The WiFi symbol and clock are always in the top right corner. The tone generator badge is beside them, or in
	// portrait under them, at the right of the breadcrumb's line, so the buttons' row has room for wide gaps.
	int xStatus = xRight;
	int nIcon = S (20);
	Wifi (xStatus - nIcon, h / 2 - nIcon / 2 - S (1), nIcon, rStatus.nWifi);
	xStatus -= nIcon + S (10);

	char Clock[8] = "--:--";
	if (rStatus.bClock)
	{
		Clock[0] = (char) ('0' + rStatus.nHour / 10 % 10);
		Clock[1] = (char) ('0' + rStatus.nHour % 10);
		Clock[3] = (char) ('0' + rStatus.nMinute / 10 % 10);
		Clock[4] = (char) ('0' + rStatus.nMinute % 10);
	}
	const TUIFont *pClock = Font (SEMIBOLD, m_bSmall ? 14 : 18);
	int wClock = TextWidth ("00:00", pClock);	// fixed width, so the symbols beside it stay put
	Text (xStatus - wClock + (wClock - TextWidth (Clock, pClock)) / 2, yBase, Clock, pClock,
	      Rgb (rStatus.bClock ? COL_TEXT : COL_DIM));
	xStatus -= wClock + nGap;

	int yLine = 0, hLine = h;		// the badge's line
	if (bTwoLines)
	{
		yLine = h;
		hLine = m_nHeaderH - h;
		yBase = yLine + (hLine + pCrumb->Ascent) / 2 - S (3);
	}
	else
	{
		xRight = xStatus;
	}
	if (rScreen.nTG >= 0)
	{
		char Badge[8];
		snprintf (Badge, sizeof Badge, "TG%d", rScreen.nTG + 1);
		bool bCycle = m_bTouch && rScreen.nTGCycle != TUIScreen::TGCycleNone && rScreen.nTGs > 1;
		bool bPressed = bCycle && rStatus.Pressed (ZoneTG);
		const TUIFont *pBadge = Font (SEMIBOLD, m_bSmall ? 12 : 14);
		int nArrow = bCycle ? S (12) : 0;
		int bh = S (26), bw = TextWidth (Badge, pBadge, 1) + S (20) + nArrow;
		int by = yLine + (hLine - bh) / 2 - (bTwoLines ? S (3) : 0);
		if (bCycle)
		{
			int wHit = bw + 2 * S (6) > m_nTouch ? bw + 2 * S (6) : m_nTouch;
			int nUnder = bTwoLines ? 0 : xHomeEnd + nButtonGap - (xRight - bw / 2 - wHit / 2);	// keep clear of Home
			if (nUnder > 0)				// (240 wide: the zone gets narrower, never under the badge)
			{
				wHit -= 2 * nUnder;
				wHit = wHit < bw ? bw : wHit;
			}
			int xHit = xRight - bw / 2 - wHit / 2;
			xHit = xHit + wHit > m_nWidth ? m_nWidth - wHit : xHit;
			RoundRect (xRight - bw, by, bw, bh, bh / 2, Rgb (bPressed ? COL_HOLD : COL_ACCENT));
			Chevron (xRight - S (13), by + bh / 2, S (9), true, S (2) * 0.8f + 0.6f, Rgb (COL_ON_ACCENT));
			m_Layout.Add (ZoneTG, xHit, yLine, wHit, hLine);
		}
		else					// only shown: an outline
		{
			RoundRect (xRight - bw, by, bw, bh, bh / 2, Rgb (COL_LINE));
			RoundRect (xRight - bw + 1, by + 1, bw - 2, bh - 2, bh / 2 - 1, Rgb (COL_HEADER));
		}
		Text (xRight - bw + S (10), by + (bh + pBadge->Ascent) / 2, Badge, pBadge,
		      Rgb (bCycle ? COL_ON_ACCENT : COL_TEXT2), 1);
		xRight -= bw + nGap;
	}

	// the breadcrumb: as many of the innermost names as fit
	int xMax = xRight - S (4);
	if (bTwoLines)
	{
		xLeft = nPad;
	}
	const char *pSep = " " CH_RQUO " ";
	if (rScreen.nCrumbs == 0)		// the top, or a tone generator's own menu or setting
	{
		char Name[24] = "MiniDexed";
		if (rScreen.nTG >= 0)
		{
			snprintf (Name, sizeof Name, "Tone Generator %d", rScreen.nTG + 1);
		}
		if (xLeft + TextWidth (Name, pCrumbLast) <= xMax)
		{
			Text (xLeft, yBase, Name, pCrumbLast, Rgb (COL_TEXT), 0, xMax);
		}
		return;
	}
	unsigned nFirst = 0;
	for (; nFirst + 1 < rScreen.nCrumbs; nFirst++)
	{
		int w = nFirst > 0 ? TextWidth (CH_ELLIPSIS, pCrumb) + TextWidth (pSep, pCrumb) : 0;
		for (unsigned i = nFirst; i < rScreen.nCrumbs; i++)
		{
			w += TextWidth (rScreen.Crumbs[i], i + 1 == rScreen.nCrumbs ? pCrumbLast : pCrumb);
			w += i + 1 < rScreen.nCrumbs ? TextWidth (pSep, pCrumb) : 0;
		}
		if (xLeft + w <= xMax)
		{
			break;
		}
	}
	int x = xLeft;
	if (nFirst > 0)
	{
		x = Text (x, yBase, CH_ELLIPSIS, pCrumb, Rgb (COL_DIM));
		x = Text (x, yBase, pSep, pCrumb, Rgb (COL_DIM));
	}
	for (unsigned i = nFirst; i < rScreen.nCrumbs; i++)
	{
		bool bLast = i + 1 == rScreen.nCrumbs;
		x = Text (x, yBase, rScreen.Crumbs[i], bLast ? pCrumbLast : pCrumb, Rgb (bLast ? COL_TEXT : COL_TEXT2), 0, xMax);
		if (!bLast)
		{
			x = Text (x, yBase, pSep, pCrumb, Rgb (COL_DIM), 0, xMax);
		}
	}
}

void CUIRender::List (const TUIScreen &rScreen, const TUIStatus &rStatus, const TRect &rArea)
{
	if (rScreen.nItems == 0)
	{
		return;
	}
	int nRowMin = m_bTouch ? m_nTouch : S (38);
	int nRows = rArea.h / nRowMin;
	nRows = nRows < 1 ? 1 : nRows;
	nRows = nRows > (int) rScreen.nItems ? (int) rScreen.nItems : nRows;
	int nRowH = rArea.h / (nRows > 3 ? nRows : 3);
	nRowH = nRowH > S (58) ? S (58) : nRowH;

	int nFirst = (int) rScreen.nSelected - (nRows - 1) / 2;
	nFirst = nFirst > (int) rScreen.nItems - nRows ? (int) rScreen.nItems - nRows : nFirst;
	nFirst = nFirst < 0 ? 0 : nFirst;

	// with touch, a long list has a column at the right with up and down buttons (72 px, 54 on the small panel), or with
	// the swipe scroller (SetListSwipe), which needs more room: a third of the short side (107 px, 80). The same in
	// either orientation. The rows end a gutter before it, so a finger going for one never hits the other
	bool bScroll = nRows < (int) rScreen.nItems;
	int nPad = S (10);
	int wScroller = bScroll ? (m_bTouch ? S (m_bListSwipe ? 107 : 72) : S (16)) : 0;
	int nGutter = bScroll && m_bTouch ? S (8) : 0;
	int x = rArea.x + nPad;
	int w = bScroll ? rArea.x + rArea.w - wScroller - nGutter - x : rArea.w - 2 * nPad;
	int yTop = rArea.y + (rArea.h - nRows * nRowH) / 2;
	const TUIFont *pItem = Font (MEDIUM, m_bSmall ? 16 : 21);
	const TUIFont *pSel = Font (SEMIBOLD, m_bSmall ? 16 : 21);

	m_Layout.nListFirst = nFirst;
	m_Layout.nListRows = nRows;
	for (int r = 0; r < nRows; r++)
	{
		unsigned n = (unsigned) (nFirst + r);
		int y = yTop + r * nRowH;
		bool bSel = n == rScreen.nSelected;
		bool bPressed = rStatus.Pressed (ZoneRow, (int) n);
		if (bSel || bPressed)
		{
			RoundRect (x, y + S (2), w, nRowH - S (4), S (8), Rgb (bPressed ? COL_PRESS : COL_SEL));
		}
		if (bSel)
		{
			RoundRect (x + S (6), y + S (12), S (4), nRowH - S (24), S (2), Rgb (COL_ACCENT));
		}
		const TUIFont *pFont = bSel ? pSel : pItem;
		int xRight = x + w - S (8);
		if (rScreen.bSubmenu[n])
		{
			Chevron (xRight - S (4), y + nRowH / 2, S (12), true, S (2) * 0.9f + 0.5f, Rgb (bSel || bPressed ? COL_TEXT2 : COL_DIM));
			xRight -= S (16);
		}
		pFont = FitFont (rScreen.Items[n], bSel ? SEMIBOLD : MEDIUM, pFont->Size, 14, xRight - x - S (18));
		Text (x + S (18), y + (nRowH + pFont->Ascent) / 2, rScreen.Items[n], pFont,
		      Rgb (bSel || bPressed ? COL_TEXT : COL_TEXT2), 0, xRight);
		if (m_bTouch)
		{
			m_Layout.Add (ZoneRow, x, y, w, nRowH, (int) n);
		}
		else if (r + 1 < nRows && !bSel && n + 1 != rScreen.nSelected)
		{
			Fill (x + S (22), y + nRowH - 1, w - S (36), 1, Rgb (COL_FAINT));
		}
	}

	if (bScroll && m_bTouch && !m_bListSwipe)
	{
		TRect Column = { rArea.x + rArea.w - wScroller, yTop, wScroller - S (6), nRows * nRowH };
		ListButtons (rScreen, rStatus, Column);
	}
	else if (bScroll)			// the scroller: a track with a thumb for the rows shown
	{
		int xZone = rArea.x + rArea.w - wScroller, nTrack = nRows * nRowH - S (8);
		int yBar = yTop + S (4);
		bool bDrag = rStatus.Pressed (ZoneScroller);
		int wBar = m_bTouch ? (m_bSmall ? 20 : 24) : S (6);	// with touch: a wide track with a chunky thumb in it
		int wThumb = m_bTouch ? (m_bSmall ? 10 : 12) + (bDrag ? 4 : 0) : S (8);
		int cx = xZone + wScroller / 2;
		if (m_bTouch)				// the whole swipe area is shaded
		{
			int wArea = wScroller - S (6);
			RoundRect (xZone, yTop + S (2), wArea, nRows * nRowH - S (4), S (10), Rgb (COL_HEADER));
			cx = xZone + wArea / 2;
		}
		RoundRect (cx - wBar / 2, yBar, wBar, nTrack, wBar / 2, Rgb (COL_TRACK));
		if (m_bTouch)
		{
			yBar += (wBar - wThumb) / 2;		// the thumb runs inside the track
			nTrack -= wBar - wThumb;
		}
		int nThumb = nTrack * nRows / (int) rScreen.nItems;
		int nMinThumb = m_bTouch ? m_nTouch * 3 / 4 : S (16);
		nThumb = nThumb < nMinThumb ? nMinThumb : nThumb;
		int nTravel = (int) rScreen.nItems - nRows;
		int yThumb = yBar + (nTrack - nThumb) * nFirst / (nTravel > 0 ? nTravel : 1);
		RoundRect (cx - wThumb / 2, yThumb, wThumb, nThumb, wThumb / 2, Rgb (bDrag ? COL_ACCENT : COL_TEXT2));
		if (m_bTouch)
		{
			m_Layout.Add (ZoneScroller, xZone, yTop, rArea.x + rArea.w - xZone, nRows * nRowH);
			m_Layout.nThumbY = yThumb;
			m_Layout.nTrackY = yBar;
			m_Layout.nTrackH = nTrack;
			m_Layout.nThumbH = nThumb;
		}
	}
}

// Up and down, one above the other, filling the list's column; faint at the list's ends (no wrap-around).
void CUIRender::ListButtons (const TUIScreen &rScreen, const TUIStatus &rStatus, const TRect &rColumn)
{
	int nGap = S (10), h = (rColumn.h - nGap) / 2;
	float fThick = S (5) < 3 ? 3.0f : (float) S (5);
	float a = S (20), b = S (11);		// the arrow: half its width and height
	for (int i = 0; i < 2; i++)
	{
		bool bUp = i == 0;
		int y = bUp ? rColumn.y + S (2) : rColumn.y + rColumn.h - h - S (2);
		int Kind = bUp ? ZoneListUp : ZoneListDown;
		bool bEnabled = bUp ? rScreen.nSelected > 0 : rScreen.nSelected + 1 < rScreen.nItems;
		uint16_t c = Button (rColumn.x, y, rColumn.w, h - S (2), rStatus.Pressed (Kind), bEnabled);
		float cx = rColumn.x + rColumn.w / 2.0f, cy = y + (h - S (2)) / 2.0f;
		float yTip = cy + (bUp ? -b : b) / 2, yEnd = cy + (bUp ? b : -b) / 2;
		Line (cx - a, yEnd, cx, yTip, fThick, c);
		Line (cx, yTip, cx + a, yEnd, fThick, c);
		m_Layout.Add (Kind, rColumn.x, y, rColumn.w, h - S (2));
	}
}

// the bar (or a row of segments for a few choices) for a value with a range, nWidth wide, its top at y
void CUIRender::Bar (const TUIScreen &rScreen, const TUIStatus &rStatus, int x, int y, int w)
{
	int nSpan = rScreen.nMax - rScreen.nMin;
	int h = S (8) < 6 ? 6 : S (8);
	if (nSpan <= 0)
	{
		return;
	}
	int nPos = rScreen.nPos < rScreen.nMin ? rScreen.nMin : rScreen.nPos > rScreen.nMax ? rScreen.nMax : rScreen.nPos;
	if (nSpan < 8)			// segments: one per choice, each a touch target
	{
		int nGap = S (6), n = nSpan + 1;
		int wSeg = (w - (n - 1) * nGap) / n;
		int x0 = x + (w - (n * wSeg + (n - 1) * nGap)) / 2;
		int hSeg = m_bTouch ? S (14) : h;
		for (int i = 0; i < n; i++)
		{
			int nValue = rScreen.nMin + i;
			bool bPressed = rStatus.Pressed (ZoneSegment, nValue);
			RoundRect (x0 + i * (wSeg + nGap), y, wSeg, hSeg, hSeg / 2,
				   Rgb (bPressed ? COL_HOLD : nValue == nPos ? COL_ACCENT : COL_TRACK));
			if (m_bTouch)
			{
				m_Layout.Add (ZoneSegment, x0 + i * (wSeg + nGap) - nGap / 2, y + hSeg / 2 - m_nTouch / 2, wSeg + nGap,
					      m_nTouch, nValue);
			}
		}
		return;
	}

	bool bDrag = rStatus.Pressed (ZoneSlider);
	RoundRect (x, y, w, h, h / 2, Rgb (COL_TRACK));
	int xPos = x + (int) ((long long) (nPos - rScreen.nMin) * w / nSpan);
	int xFrom = x;
	if (rScreen.bCentred)
	{
		xFrom = x + (int) ((long long) (rScreen.nCentre - rScreen.nMin) * w / nSpan);
		Fill (xFrom - S (1), y - S (5), S (2) < 2 ? 2 : S (2), h + S (10), Rgb (COL_DIM));
	}
	int xa = xFrom < xPos ? xFrom : xPos, xb = xFrom < xPos ? xPos : xFrom;
	if (xb - xa >= 2)
	{
		RoundRect (xa, y, xb - xa, h, h / 2, Rgb (COL_ACCENT));
	}
	int nKnob = bDrag ? S (15) : S (12);
	Disc ((float) xPos, y + h / 2.0f, nKnob, Rgb (bDrag ? COL_HOLD : COL_ACCENT));
	Disc ((float) xPos, y + h / 2.0f, nKnob - (S (3) < 2 ? 2 : S (3)), Rgb (COL_TEXT));
	if (m_bTouch)
	{
		int nMargin = S (16);
		m_Layout.Add (ZoneSlider, x - nMargin, y + h / 2 - m_nTouch / 2, w + 2 * nMargin, m_nTouch);
		m_Layout.nSliderX = x;
		m_Layout.nSliderW = w;
	}

	// the ends of the range, under the bar
	const TUIFont *pFont = Font (MEDIUM, m_bSmall ? 12 : 14);
	char Min[12], Max[12];
	int nMin = rScreen.nMin, nMax = rScreen.nMax;
	if (rScreen.bCentred)
	{
		nMin -= rScreen.nCentre;
		nMax -= rScreen.nCentre;
	}
	snprintf (Min, sizeof Min, "%d", nMin);
	snprintf (Max, sizeof Max, nMax > 0 && rScreen.bCentred ? "+%d" : "%d", nMax);
	int yText = y + h + S (16) + pFont->Ascent;
	Text (x, yText, Min, pFont, Rgb (COL_DIM));
	Text (x + w - TextWidth (Max, pFont), yText, Max, pFont, Rgb (COL_DIM));
}

// The row of buttons under a value: - at the left, + at the right, and between them the alternate stepper (operator,
// bank, cursor) and OK when the screen has them.
void CUIRender::ValueButtons (const TUIScreen &rScreen, const TUIStatus &rStatus, int y, int h)
{
	int nPad = S (12), nGap = S (10);
	bool bAlt = rScreen.AltLabel[0] != '\0', bOK = rScreen.bOK;
	int nUnits = 2 + (bAlt ? 2 : 0) + (bOK ? 1 : 0);
	int nSlots = 2 + (bAlt ? 1 : 0) + (bOK ? 1 : 0);
	int u = (m_nWidth - 2 * nPad - (nSlots - 1) * nGap) / nUnits;
	u = u > S (104) ? S (104) : u;
	float fThick = S (4) < 3 ? 3.0f : (float) S (4);
	int nGlyph = S (24);

	// - and +
	int xMinus = nPad, xPlus = m_nWidth - nPad - u;
	uint16_t c = Button (xMinus, y, u, h, rStatus.Pressed (ZoneMinus), rScreen.bLeft);
	Line (xMinus + u / 2 - nGlyph / 2.0f, y + h / 2.0f, xMinus + u / 2 + nGlyph / 2.0f, y + h / 2.0f, fThick, c);
	m_Layout.Add (ZoneMinus, xMinus, y, u, h);
	c = Button (xPlus, y, u, h, rStatus.Pressed (ZonePlus), rScreen.bRight);
	Line (xPlus + u / 2 - nGlyph / 2.0f, y + h / 2.0f, xPlus + u / 2 + nGlyph / 2.0f, y + h / 2.0f, fThick, c);
	Line (xPlus + u / 2.0f, y + h / 2.0f - nGlyph / 2.0f, xPlus + u / 2.0f, y + h / 2.0f + nGlyph / 2.0f, fThick, c);
	m_Layout.Add (ZonePlus, xPlus, y, u, h);

	// the middle: centred between them
	int wMiddle = (bAlt ? 2 * u : 0) + (bOK ? u : 0) + (bAlt && bOK ? nGap : 0);
	int x = (m_nWidth - wMiddle) / 2;
	const TUIFont *pFont = Font (SEMIBOLD, m_bSmall ? 14 : 18);
	if (bAlt)
	{
		int w = 2 * u;
		bool bDown = rStatus.Pressed (ZoneAltDown), bUp = rStatus.Pressed (ZoneAltUp);
		RoundRect (x, y, w, h, S (10), Rgb (COL_SEL));
		int wEnd = S (32);			// the arrows at the ends; the pressed one lights up
		if (bDown || bUp)
		{
			RoundRect (bDown ? x : x + w - wEnd, y, wEnd, h, S (10), Rgb (COL_ACCENT));
		}
		Chevron (x + wEnd / 2, y + h / 2, S (16), false, S (3) * 0.8f + 0.6f, Rgb (bDown ? COL_ON_ACCENT : COL_TEXT));
		Chevron (x + w - wEnd / 2, y + h / 2, S (16), true, S (3) * 0.8f + 0.6f, Rgb (bUp ? COL_ON_ACCENT : COL_TEXT));
		const TUIFont *pAlt = FitFont (rScreen.AltLabel, SEMIBOLD, m_bSmall ? 14 : 18, 11, w - 2 * wEnd - S (4));
		Text (x + w / 2 - TextWidth (rScreen.AltLabel, pAlt) / 2, y + (h + pAlt->Ascent) / 2, rScreen.AltLabel, pAlt,
		      Rgb (COL_TEXT), 0, x + w - wEnd);
		m_Layout.Add (ZoneAltDown, x, y, w / 2, h);
		m_Layout.Add (ZoneAltUp, x + w / 2, y, w - w / 2, h);
		x += w + nGap;
	}
	if (bOK)
	{
		c = Button (x, y, u, h, rStatus.Pressed (ZoneOK), true);
		if (!rStatus.Pressed (ZoneOK))
		{
			RoundRect (x, y, u, h, S (10), Rgb (COL_ACCENT));
			c = Rgb (COL_ON_ACCENT);
		}
		else
		{
			RoundRect (x, y, u, h, S (10), Rgb (COL_HOLD));
		}
		Text (x + u / 2 - TextWidth ("OK", pFont) / 2, y + (h + pFont->Ascent) / 2, "OK", pFont, c);
		m_Layout.Add (ZoneOK, x, y, u, h);
	}
}

void CUIRender::Value (const TUIScreen &rScreen, const TUIStatus &rStatus, const TRect &rArea)
{
	int nSide = S (20);
	int wText = rArea.w - 2 * nSide;
	int hButtons = m_bTouch ? (m_nTouch > S (54) ? m_nTouch : S (54)) : 0;
	int nBottom = m_bTouch ? S (10) : 0;
	TRect Area = rArea;
	Area.h -= hButtons + nBottom;

	const TUIFont *pLabel = Font (SEMIBOLD, m_bSmall ? 12 : 14);
	const TUIFont *pBig = StableFont (rScreen.Value, SEMIBOLD, m_bSmall ? 40 : 50, 16, wText);
	const TUIFont *pSub = Font (MEDIUM, m_bSmall ? 14 : 18);
	bool bSub = rScreen.Sub[0] != '\0';
	bool bBar = rScreen.bRange && rScreen.nMax > rScreen.nMin;
	bool bSegments = bBar && rScreen.nMax - rScreen.nMin < 8;

	// stack: label, value, sub, bar (with its numbers)
	int hLabel = pLabel->Ascent + S (12);
	int hBig = pBig->Ascent + S (4);
	int hSub = bSub ? S (10) + pSub->Ascent : 0;
	int nBarGap = S (m_bPortrait ? 34 : 24);
	int hBar = bBar ? nBarGap + S (14) + (bSegments ? 0 : S (16) + Font (MEDIUM, m_bSmall ? 12 : 14)->Ascent) : 0;
	int y = Area.y + (Area.h - (hLabel + hBig + hSub + hBar)) / 2;

	char Label[TUIScreen::TextLength];
	unsigned i = 0;
	for (; rScreen.Title[i] != '\0' && i < sizeof Label - 1; i++)
	{
		char ch = rScreen.Title[i];
		Label[i] = ch >= 'a' && ch <= 'z' ? (char) (ch - 'a' + 'A') : ch;
	}
	Label[i] = '\0';
	int cx = Area.x + Area.w / 2;
	TextCentred (cx, y + pLabel->Ascent, Label, pLabel, Rgb (COL_TEXT2), 2);
	y += hLabel;

	int wValue = TextWidth (rScreen.Value, pBig);
	Text (cx - wValue / 2 > Area.x + nSide ? cx - wValue / 2 : Area.x + nSide, y + pBig->Ascent, rScreen.Value, pBig,
	      Rgb (COL_TEXT), 0, Area.x + Area.w - nSide);
	y += hBig;

	if (bSub)
	{
		TextCentred (cx, y + S (10) + pSub->Ascent, rScreen.Sub, pSub, Rgb (COL_TEXT2));
		y += hSub;
	}
	if (bBar)
	{
		int wBar = Area.w - 2 * S (40);
		wBar = wBar > S (400) ? S (400) : wBar;
		if (bSegments)
		{
			int n = rScreen.nMax - rScreen.nMin + 1;
			int wMax = n * S (64);
			wBar = wBar > wMax ? wMax : wBar;
		}
		Bar (rScreen, rStatus, cx - wBar / 2, y + nBarGap, wBar);
	}
	if (m_bTouch)
	{
		ValueButtons (rScreen, rStatus, rArea.y + rArea.h - nBottom - hButtons, hButtons);
	}
}

void CUIRender::Voice (const TUIScreen &rScreen, const TUIStatus &rStatus, const TRect &rArea)
{
	int nSide = S (20);
	int wText = rArea.w - 2 * nSide - S (24);
	int hButtons = m_bTouch ? (m_nTouch > S (54) ? m_nTouch : S (54)) : 0;
	int nBottom = m_bTouch ? S (10) : 0;
	TRect Area = rArea;
	Area.h -= hButtons + nBottom;

	const TUIFont *pNumber = Font (SEMIBOLD, m_bSmall ? 21 : 26);
	const TUIFont *pBank = Font (MEDIUM, m_bSmall ? 14 : 18);
	const TUIFont *pName = StableFont (rScreen.Value, SEMIBOLD, m_bSmall ? 40 : 50, 16, wText);

	char Number[16];
	snprintf (Number, sizeof Number, "%03u:%03u", rScreen.nBank % 1000, rScreen.nVoice % 1000);

	// the number and the bank's name share a line when they fit, else the name goes under the number
	int wNumber = TextWidth (Number, pNumber);
	int wBank = rScreen.Sub[0] != '\0' ? TextWidth (rScreen.Sub, pBank) : 0;
	bool bOneLine = wBank == 0 || wNumber + S (14) + wBank <= wText;
	int hTop = pNumber->Ascent + (bOneLine ? 0 : S (8) + pBank->Ascent);
	int nPad = S (14);
	int hLcd = pName->Ascent + 2 * nPad + S (4);
	int nGap = S (m_bPortrait ? 30 : 18);
	int y = Area.y + (Area.h - (hTop + nGap + hLcd)) / 2;
	int cx = Area.x + Area.w / 2;

	if (bOneLine)
	{
		int x = cx - (wNumber + (wBank ? S (14) + wBank : 0)) / 2;
		x = Text (x, y + pNumber->Ascent, Number, pNumber, Rgb (COL_LED));
		if (wBank)
		{
			Text (x + S (14), y + pNumber->Ascent, rScreen.Sub, pBank, Rgb (COL_TEXT2), 0, Area.x + Area.w - nSide);
		}
	}
	else
	{
		TextCentred (cx, y + pNumber->Ascent, Number, pNumber, Rgb (COL_LED));
		int x = cx - wBank / 2;
		x = x < Area.x + nSide ? Area.x + nSide : x;
		Text (x, y + pNumber->Ascent + S (8) + pBank->Ascent, rScreen.Sub, pBank, Rgb (COL_TEXT2), 0, Area.x + Area.w - nSide);
	}
	y += hTop + nGap;

	// the name on a grey LCD, as on the DX7; a sideways swipe on it steps (a carousel)
	int xLcd = Area.x + nSide, wLcd = Area.w - 2 * nSide;
	bool bSwipe = rStatus.Pressed (ZoneCarousel);
	if (bSwipe)
	{
		RoundRect (xLcd - S (3), y - S (3), wLcd + S (6), hLcd + S (6), S (9), Rgb (COL_ACCENT));
	}
	RoundRect (xLcd, y, wLcd, hLcd, S (6), Rgb (COL_LCD));
	int yBase = y + nPad + pName->Ascent;
	int wName = TextWidth (rScreen.Value, pName);
	int xName = cx - wName / 2 < xLcd + S (12) ? xLcd + S (12) : cx - wName / 2;
	Text (xName, yBase, rScreen.Value, pName, Rgb (COL_LCD_TEXT), 0, xLcd + wLcd - S (12));
	if (m_bTouch)
	{
		m_Layout.Add (ZoneCarousel, xLcd, y - S (8), wLcd, hLcd + S (16));

		// previous and next
		int yB = rArea.y + rArea.h - nBottom - hButtons, nPadB = S (12);
		int u = (m_nWidth - 2 * nPadB - S (12)) / 2;
		u = u > S (170) ? S (170) : u;
		const TUIFont *pFont = Font (SEMIBOLD, m_bSmall ? 14 : 18);
		float fThick = S (3) * 0.8f + 0.6f;
		int xPrev = nPadB, xNext = m_nWidth - nPadB - u;
		uint16_t c = Button (xPrev, yB, u, hButtons, rStatus.Pressed (ZonePrev), rScreen.bLeft);
		int wT = TextWidth ("Prev", pFont), xT = xPrev + (u - wT) / 2 + S (8);
		Chevron (xT - S (14), yB + hButtons / 2, S (16), false, fThick, c);
		Text (xT, yB + (hButtons + pFont->Ascent) / 2, "Prev", pFont, c);
		m_Layout.Add (ZonePrev, xPrev, yB, u, hButtons);

		c = Button (xNext, yB, u, hButtons, rStatus.Pressed (ZoneNext), rScreen.bRight);
		wT = TextWidth ("Next", pFont);
		xT = xNext + (u - wT) / 2 - S (8);
		Text (xT, yB + (hButtons + pFont->Ascent) / 2, "Next", pFont, c);
		Chevron (xT + wT + S (14), yB + hButtons / 2, S (16), true, fThick, c);
		m_Layout.Add (ZoneNext, xNext, yB, u, hButtons);
	}
}

void CUIRender::Message (const TUIScreen &rScreen, const TRect &rArea)
{
	int nSide = S (24);
	const TUIFont *pLabel = Font (SEMIBOLD, m_bSmall ? 12 : 14);
	const TUIFont *pBig = StableFont (rScreen.Value, SEMIBOLD, m_bSmall ? 32 : 40, 16, rArea.w - 2 * nSide);
	const TUIFont *pSub = Font (MEDIUM, m_bSmall ? 14 : 18);
	bool bTitle = rScreen.Title[0] != '\0', bSub = rScreen.Sub[0] != '\0';
	int h = pBig->Ascent + (bTitle ? pLabel->Ascent + S (16) : 0) + (bSub ? S (14) + pSub->Ascent : 0);
	int y = rArea.y + (rArea.h - h) / 2;
	int cx = rArea.x + rArea.w / 2;
	if (bTitle)
	{
		TextCentred (cx, y + pLabel->Ascent, rScreen.Title, pLabel, Rgb (COL_TEXT2), 1);
		y += pLabel->Ascent + S (16);
	}
	int w = TextWidth (rScreen.Value, pBig);
	Text (cx - w / 2 < nSide ? nSide : cx - w / 2, y + pBig->Ascent, rScreen.Value, pBig, Rgb (COL_TEXT), 0, rArea.x + rArea.w - nSide);
	if (bSub)
	{
		w = TextWidth (rScreen.Sub, pSub);
		Text (cx - w / 2 < nSide ? nSide : cx - w / 2, y + pBig->Ascent + S (14) + pSub->Ascent, rScreen.Sub, pSub, Rgb (COL_TEXT2), 0,
		      rArea.x + rArea.w - nSide);
	}
}

void CUIRender::Render (const TUIScreen &rScreen, const TUIStatus &rStatus)
{
	m_Layout.Clear ();
	Fill (0, 0, m_nWidth, m_nHeight, Rgb (COL_BG));
	Header (rScreen, rStatus);

	TRect Area;
	Area.x = 0;
	Area.y = m_nHeaderH + S (4);
	Area.w = m_nWidth;
	Area.h = m_nHeight - Area.y;

	switch (rScreen.Kind)
	{
	case TUIScreen::KindList:	List (rScreen, rStatus, Area);		break;
	case TUIScreen::KindValue:	Value (rScreen, rStatus, Area);		break;
	case TUIScreen::KindVoice:	Voice (rScreen, rStatus, Area);		break;
	default:			Message (rScreen, Area);		break;
	}
}
