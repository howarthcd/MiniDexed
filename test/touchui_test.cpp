// PC test for src/touchui.cpp, with the zones the real renderer draws (a fake menu answers the events):
//   g++ -O2 -Isrc test/touchui_test.cpp src/touchui.cpp src/uirender.cpp src/uifonts.cpp -o touchuitest && ./touchuitest
#include "touchui.h"
#include "uirender.h"
#include <stdio.h>
#include <string.h>
#include <vector>
#include <string>

static TUIScreen s_Screen;		// what the "menu" shows
static std::string s_Log;		// the events, one letter each
static int s_nFailed;
static unsigned s_nNow;

static void Handler (CSwipeGesture::TEvent Event, void *)
{
	static const char Code[] = "UDudSBH";	// as swipegesture_test
	s_Log += Code[Event];
	TUIScreen &S = s_Screen;
	switch (Event)				// a menu that moves as the real one does (no wrap-around in the test)
	{
	case CSwipeGesture::EventStepUp:
		if (S.Kind == TUIScreen::KindList && S.nSelected + 1 < S.nItems) S.nSelected++;
		if (S.Kind == TUIScreen::KindValue && S.nPos < S.nMax) S.nPos += S.nMax > 1000 ? 8 : 1;	// a big range steps by 8
		if (S.nPos > S.nMax) S.nPos = S.nMax;
		break;
	case CSwipeGesture::EventStepDown:
		if (S.Kind == TUIScreen::KindList && S.nSelected > 0) S.nSelected--;
		if (S.Kind == TUIScreen::KindValue && S.nPos > S.nMin) S.nPos -= S.nMax > 1000 ? 8 : 1;
		if (S.nPos < S.nMin) S.nPos = S.nMin;
		break;
	case CSwipeGesture::EventPressAndStepUp:
		if (S.nTGCycle == TUIScreen::TGCyclePressStep && S.nTG + 1 < (int) S.nTGs) S.nTG++;
		break;
	case CSwipeGesture::EventPressAndStepDown:
		if (S.nTGCycle == TUIScreen::TGCyclePressStep && S.nTG > 0) S.nTG--;
		break;
	default:
		break;
	}
}

static void Check (const char *pName, bool bOK, const std::string &rGot = "")
{
	if (!bOK)
	{
		printf ("FAIL %s %s\n", pName, rGot.c_str ());
		s_nFailed++;
	}
}

static std::vector<uint16_t> s_Frame;
static CUIRender *s_pRender;

static int s_nOverlaps, s_nGapFails;

static bool Header (int Kind) { return Kind == ZoneBack || Kind == ZoneHome || Kind == ZoneTG; }

// the header's buttons (back, home, TG badge) must be at least 24 px apart (20 on the small panel), with and without
// the clock and WiFi symbol; back and home side by side at the left with nothing between them
static int s_nMinGap;

static void CheckGaps (const TUILayout &L)
{
	for (unsigned i = 0; i < L.nZones; i++)
	{
		for (unsigned j = i + 1; j < L.nZones; j++)
		{
			const TUIZone &A = L.Zones[i], &B = L.Zones[j];
			if (!Header (A.Kind) || !Header (B.Kind) || A.y >= B.y + B.h || B.y >= A.y + A.h)	// (side by side only)
			{
				continue;
			}
			int nGap = A.x < B.x ? B.x - (A.x + A.w) : A.x - (B.x + B.w);
			if (nGap < s_nMinGap && s_nGapFails++ < 5)
			{
				printf ("header gap %d px between kind %d and %d\n", nGap, A.Kind, B.Kind);
			}
		}
	}
}

static void Draw (CTouchUI &T)
{
	TUIStatus Status;
	memset (&Status, 0, sizeof Status);
	Status.nWifi = TUIStatus::WifiUp;
	Status.bClock = true;
	Status.nHour = 23;
	s_pRender->Render (s_Screen, Status);
	CheckGaps (s_pRender->GetLayout ());
	memset (&Status, 0, sizeof Status);		// no network: nothing between the badge and Home
	s_pRender->Render (s_Screen, Status);
	const TUILayout &L = s_pRender->GetLayout ();
	CheckGaps (L);
	T.SetLayout (L);
	for (unsigned i = 0; i < L.nZones; i++)		// no touch may land on two controls
	{
		for (unsigned j = i + 1; j < L.nZones; j++)
		{
			const TUIZone &A = L.Zones[i], &B = L.Zones[j];
			if (A.x < B.x + B.w && B.x < A.x + A.w && A.y < B.y + B.h && B.y < A.y + A.h && s_nOverlaps++ < 5)
			{
				printf ("overlap: kind %d (%d,%d %dx%d) and kind %d (%d,%d %dx%d)\n", A.Kind, A.x, A.y, A.w, A.h,
					B.Kind, B.x, B.y, B.w, B.h);
			}
		}
	}
}

// A finger from (x0, y0) to (x1, y1) over nMs (8 ms polls, redrawn each time as on the Pi), held nHoldMs, lifted.
static void Touch (CTouchUI &T, int x0, int y0, int x1, int y1, unsigned nMs, unsigned nHoldMs = 0)
{
	for (unsigned t = 0; t <= nMs; t += 8)
	{
		T.Update (true, x0 + (x1 - x0) * (int) t / (int) (nMs ? nMs : 1), y0 + (y1 - y0) * (int) t / (int) (nMs ? nMs : 1), s_nNow += 8);
		Draw (T);
	}
	for (unsigned t = 0; t < nHoldMs; t += 8)
	{
		T.Update (true, x1, y1, s_nNow += 8);
		Draw (T);
	}
	for (unsigned i = 0; i < 40; i++)		// lifted, and long enough for any stepping to finish
	{
		T.Update (false, 0, 0, s_nNow += 8);
		Draw (T);
	}
}

// Readings as given (8 ms apart, redrawn each time), then nUpMs with the finger lifted.
static void Stream (CTouchUI &T, const std::vector<std::pair<int, int>> &rXY, unsigned nUpMs = 320)
{
	for (auto &p : rXY)
	{
		T.Update (true, p.first, p.second, s_nNow += 8);
		Draw (T);
	}
	for (unsigned t = 0; t < nUpMs; t += 8)
	{
		T.Update (false, 0, 0, s_nNow += 8);
		Draw (T);
	}
}

static std::vector<std::pair<int, int>> Still (int x, int y, unsigned n)
{
	return std::vector<std::pair<int, int>> (n, std::make_pair (x, y));
}

static std::vector<std::pair<int, int>> operator+ (std::vector<std::pair<int, int>> a, const std::vector<std::pair<int, int>> &b)
{
	a.insert (a.end (), b.begin (), b.end ());
	return a;
}

static const TUIZone *Find (int Kind, int Param = 0)
{
	const TUILayout &L = s_pRender->GetLayout ();
	for (unsigned i = 0; i < L.nZones; i++)
	{
		if (L.Zones[i].Kind == Kind && (Kind != ZoneRow && Kind != ZoneSegment ? true : L.Zones[i].Param == Param))
		{
			return &L.Zones[i];
		}
	}
	return 0;
}

static void List (unsigned nItems, unsigned nSelected)
{
	s_Screen.Clear ();
	s_Screen.Kind = TUIScreen::KindList;
	for (unsigned i = 0; i < nItems; i++)
	{
		snprintf (s_Screen.Items[i], TUIScreen::NameLength, "Item %u", i);
	}
	s_Screen.nItems = nItems;
	s_Screen.nSelected = nSelected;
	s_Screen.bBack = s_Screen.bHome = true;
}

static void Value (int nMin, int nMax, int nPos)
{
	s_Screen.Clear ();
	s_Screen.Kind = TUIScreen::KindValue;
	strcpy (s_Screen.Title, "Volume");
	s_Screen.bRange = true;
	s_Screen.nMin = nMin; s_Screen.nMax = nMax; s_Screen.nPos = nPos;
	s_Screen.bLeft = s_Screen.bRight = true;
	s_Screen.bBack = s_Screen.bHome = true;
	s_Screen.nTG = 0; s_Screen.nTGs = 4; s_Screen.nTGCycle = TUIScreen::TGCyclePressStep;
}

static void Run (unsigned w, unsigned h)
{
	s_Frame.assign (w * h, 0);
	CUIRender Render (s_Frame.data (), w, h);
	s_pRender = &Render;
	CTouchUI T (Handler, 0);
	s_nMinGap = (w < 300 || h < 300) ? 20 : 24;
	int nTouch = Render.GetTouchSize ();
	T.SetMetrics (nTouch / 4, nTouch, 450, 110);
	T.SetScreen (&s_Screen);
	char Name[64];
	auto N = [&] (const char *p) { snprintf (Name, sizeof Name, "%ux%u %s", w, h, p); return Name; };

	// a tap on a row: steps to it, then select
	List (20, 0);
	Draw (T);
	const TUIZone *pRow = Find (ZoneRow, 2);
	s_Log.clear ();
	Touch (T, pRow->x + pRow->w / 2, pRow->y + pRow->h / 2, pRow->x + pRow->w / 2 + 3, pRow->y + pRow->h / 2 + 3, 80);
	Check (N ("row tap"), s_Log == "UUS" && s_Screen.nSelected == 2, s_Log);

	// a row moved past the slop: no tap, and a drag on the rows does nothing
	List (20, 5);
	Draw (T);
	pRow = Find (ZoneRow, 5);
	s_Log.clear ();
	int y = pRow->y + pRow->h / 2;
	Touch (T, pRow->x + 20, y, pRow->x + 20, y - 3 * pRow->h - pRow->h / 2, 400);
	Check (N ("no drag scroll"), s_Log.empty () && s_Screen.nSelected == 5, s_Log);

	// a short swipe that stays inside its row selects nothing
	List (20, 5);
	Draw (T);
	pRow = Find (ZoneRow, 5);
	s_Log.clear ();
	y = pRow->y + pRow->h - 4;
	Touch (T, pRow->x + 20, y, pRow->x + 20, y - pRow->h + 8, 120);
	Touch (T, pRow->x + 20, y, pRow->x + 70, y, 120);
	Check (N ("short swipe"), s_Log.empty (), s_Log);

	// up and down buttons: a tap = one step, held repeats, stop at the ends (no wrap, no select)
	List (30, 0);
	Draw (T);
	{
		const TUIZone *pUp = Find (ZoneListUp), *pDown = Find (ZoneListDown);
		pRow = Find (ZoneRow, 2);
		Check (N ("list buttons"), pUp && pDown && !Find (ZoneScroller));
		TUIZone Up = *pUp, Down = *pDown;
		int nWidth = (h < 300 || w < 300) ? 48 : 64;
		Check (N ("list button size"), Down.w >= nWidth && Up.h >= nTouch && Down.h >= nTouch
					       && pRow->x + pRow->w + 4 <= Down.x, std::to_string (Down.w) + "x" + std::to_string (Down.h));
		int x = Down.x + Down.w / 2, yDown = Down.y + Down.h / 2, yUp = Up.y + Up.h / 2;
		s_Log.clear ();
		Touch (T, x, yDown, x, yDown, 60);
		Check (N ("list down"), s_Log == "U" && s_Screen.nSelected == 1, s_Log);
		s_Log.clear ();
		Touch (T, x, yUp, x, yUp, 60);
		Check (N ("list up"), s_Log == "D" && s_Screen.nSelected == 0, s_Log);
		s_Log.clear ();
		Touch (T, x, yUp, x, yUp, 60);
		Check (N ("list top"), s_Log.empty () && s_Screen.nSelected == 0, s_Log);
		Touch (T, x, yDown, x, yDown, 0, 1000);		// 450 ms, then every 110 ms
		Check (N ("list held"), s_Screen.nSelected >= 5 && s_Screen.nSelected <= 7
					&& s_Log.find ('S') == std::string::npos, s_Log);
		Touch (T, x, yDown, x, yDown, 0, 5000);
		Check (N ("list bottom"), s_Screen.nSelected == 29, std::to_string (s_Screen.nSelected));
	}

	// the swipe scroller (not in use, but kept)
	Render.SetListSwipe (true);

	// the scroller: the thumb to the bottom = the last item; a tap above the thumb = a page up
	List (30, 0);
	Draw (T);
	const TUIZone *pScroll = Find (ZoneScroller);
	Check (N ("scroller"), pScroll != 0);
	if (pScroll)
	{
		const TUILayout &L = Render.GetLayout ();
		int x = pScroll->x + pScroll->w / 2;
		s_Log.clear ();
		Touch (T, x, L.nThumbY + 4, x, pScroll->y + pScroll->h + 40, 300, 200);
		Check (N ("thumb drag"), s_Screen.nSelected == 29 && s_Log.find ('S') == std::string::npos, s_Log);
		Draw (T);
		int nPage = Render.GetLayout ().nListRows - 1;
		const TUILayout &L2 = Render.GetLayout ();
		Touch (T, x, L2.nThumbY - 10, x, L2.nThumbY - 10, 60);
		Check (N ("page up"), s_Screen.nSelected == (unsigned) (29 - nPage));

		// the column is wide; a touch at its left edge, beside a row, pages and never selects the row
		int nWant = 107;
		if (h < 300 || w < 300) nWant = 80;
		Check (N ("scroller width"), pScroll->w >= nWant && pScroll->h >= 3 * nTouch, std::to_string (pScroll->w));
		List (30, 0);
		Draw (T);
		pScroll = Find (ZoneScroller);
		pRow = Find (ZoneRow, 2);
		Check (N ("gutter"), pRow->x + pRow->w + 4 <= pScroll->x);
		s_Log.clear ();
		Touch (T, pScroll->x + 1, pRow->y + pRow->h / 2, pScroll->x + 1, pRow->y + pRow->h / 2, 60);
		Check (N ("edge tap pages"), s_Log.find ('S') == std::string::npos && s_Screen.nSelected == (unsigned) nPage, s_Log);

		// a drag from the track (not the thumb) that wanders far to the left over the rows: still the scroller
		List (30, 0);
		Draw (T);
		const TUILayout &L3 = Render.GetLayout ();
		s_Log.clear ();
		Touch (T, x, L3.nThumbY + L3.nThumbH + 20, x - 200, pScroll->y + pScroll->h + 40, 400, 200);
		Check (N ("track drag wanders"), s_Screen.nSelected == 29 && s_Log.find ('S') == std::string::npos, s_Log);
	}

	Render.SetListSwipe (false);

	// value: + tapped, - held (repeats), the bar dragged, steps never more than a few per poll
	Value (0, 127, 100);
	Draw (T);
	const TUIZone *pPlus = Find (ZonePlus), *pMinus = Find (ZoneMinus);
	s_Log.clear ();
	Touch (T, pPlus->x + 10, pPlus->y + 10, pPlus->x + 10, pPlus->y + 10, 50);
	Check (N ("plus"), s_Log == "U" && s_Screen.nPos == 101, s_Log);
	s_Log.clear ();
	Touch (T, pMinus->x + 10, pMinus->y + 10, pMinus->x + 10, pMinus->y + 10, 0, 1000);	// 450 ms, then every 110 ms
	Check (N ("minus held"), s_Log.size () >= 5 && s_Log.size () <= 7 && s_Log.find ('U') == std::string::npos, s_Log);

	// held longer, - / + go faster on a wide range (and by one on a narrow one)
	Value (0, 127, 0);
	Draw (T);
	pPlus = Find (ZonePlus);
	{
		TUIZone Plus = *pPlus;
		Touch (T, Plus.x + 10, Plus.y + 10, Plus.x + 10, Plus.y + 10, 0, 3500);
		Check (N ("held faster"), s_Screen.nPos > 50 && s_Screen.nPos <= 127, std::to_string (s_Screen.nPos));
		Value (0, 12, 0);
		Draw (T);
		Touch (T, Plus.x + 10, Plus.y + 10, Plus.x + 10, Plus.y + 10, 0, 1500);
		Check (N ("held narrow"), s_Screen.nPos >= 8 && s_Screen.nPos <= 11, std::to_string (s_Screen.nPos));
	}

	Value (0, 127, 64);
	Draw (T);
	const TUILayout &L = Render.GetLayout ();
	const TUIZone *pSlider = Find (ZoneSlider);
	s_Log.clear ();
	int ys = pSlider->y + pSlider->h / 2;
	unsigned nMaxBurst = 0;
	{
		// to the left end, polling by hand to count the steps per poll
		for (unsigned t = 0; t <= 200; t += 8)
		{
			size_t n = s_Log.size ();
			T.Update (true, L.nSliderX + L.nSliderW / 2 - (L.nSliderW / 2 + 30) * (int) t / 200, ys, s_nNow += 8);
			nMaxBurst = s_Log.size () - n > nMaxBurst ? (unsigned) (s_Log.size () - n) : nMaxBurst;
			Draw (T);
		}
		for (unsigned i = 0; i < 40; i++)
		{
			size_t n = s_Log.size ();
			T.Update (i < 20, L.nSliderX - 30, ys, s_nNow += 8);
			nMaxBurst = s_Log.size () - n > nMaxBurst ? (unsigned) (s_Log.size () - n) : nMaxBurst;
			Draw (T);
		}
	}
	Check (N ("slider to 0"), s_Screen.nPos == 0 && nMaxBurst <= 6, s_Log);
	// a tap three quarters along
	Touch (T, L.nSliderX + L.nSliderW * 3 / 4, ys, L.nSliderX + L.nSliderW * 3 / 4, ys, 40);
	Check (N ("slider tap"), s_Screen.nPos >= 94 && s_Screen.nPos <= 96);
	// down on the bar, then off it over the buttons and back along: it keeps following x, no button acts
	Value (0, 127, 64);
	Draw (T);
	s_Log.clear ();
	Touch (T, L.nSliderX + L.nSliderW / 2, ys, L.nSliderX + L.nSliderW / 4, (int) h - 5, 300, 100);
	Check (N ("slider wanders"), s_Screen.nPos >= 30 && s_Screen.nPos <= 34
				     && s_Log.find_first_not_of ('D') == std::string::npos, s_Log);

	// a big range that steps by 8: no flicker around the target
	Value (0, 16383, 8000);
	Draw (T);
	s_Log.clear ();
	Touch (T, L.nSliderX + L.nSliderW / 4, ys, L.nSliderX + L.nSliderW / 4, ys, 40, 300);
	int nWant = 16383 / 4;
	Check (N ("big range"), s_Screen.nPos > nWant - 8 && s_Screen.nPos < nWant + 8 && s_Log.find ("UD") == std::string::npos
				&& s_Log.find ("DU") == std::string::npos, s_Log);

	// segments
	Value (0, 5, 4);
	Draw (T);
	const TUIZone *pSeg = Find (ZoneSegment, 1);
	s_Log.clear ();
	Touch (T, pSeg->x + pSeg->w / 2, pSeg->y + pSeg->h / 2, pSeg->x + pSeg->w / 2, pSeg->y + pSeg->h / 2, 40);
	Check (N ("segment"), s_Log == "DDD" && s_Screen.nPos == 1, s_Log);

	// header: back, home, TG badge (press-and-step; from the last one back to the first)
	const TUIZone *pBack = Find (ZoneBack), *pHome = Find (ZoneHome), *pTG = Find (ZoneTG);
	s_Log.clear ();
	Touch (T, pBack->x + 5, pBack->y + 5, pBack->x + 5, pBack->y + 5, 40);
	Touch (T, pHome->x + 5, pHome->y + 5, pHome->x + 5, pHome->y + 5, 40);
	Check (N ("back home"), s_Log == "BH", s_Log);
	Check (N ("touch size"), pBack->w >= 40 && pBack->h >= 40 && pHome->w >= 40 && pTG->h >= 40 && pTG->w >= 40);
	Check (N ("back then home"), pBack->w > pHome->w && pBack->x == 0 && pHome->x > pBack->x + pBack->w
				     && pHome->x - (pBack->x + pBack->w) <= 32 && pTG->x > pHome->x);
	for (unsigned i = 0; i < Render.GetLayout ().nZones; i++)	// nothing between back and home
	{
		const TUIZone &Z = Render.GetLayout ().Zones[i];
		Check (N ("between"), Z.Kind == ZoneBack || Z.Kind == ZoneHome || Z.x >= pHome->x + pHome->w || Z.y >= pBack->h);
	}
	s_Log.clear ();
	Touch (T, pTG->x + pTG->w / 2, pTG->y + 5, pTG->x + pTG->w / 2, pTG->y + 5, 40);
	Check (N ("TG next"), s_Log == "u" && s_Screen.nTG == 1, s_Log);
	s_Screen.nTG = 3;
	s_Log.clear ();
	Touch (T, pTG->x + pTG->w / 2, pTG->y + 5, pTG->x + pTG->w / 2, pTG->y + 5, 40);
	Check (N ("TG wrap"), s_Log == "ddd" && s_Screen.nTG == 0, s_Log);
	s_Screen.nTGCycle = TUIScreen::TGCycleMenu;
	s_Screen.nTG = 1;
	Draw (T);
	pTG = Find (ZoneTG);
	s_Log.clear ();
	Touch (T, pTG->x + pTG->w / 2, pTG->y + 5, pTG->x + pTG->w / 2, pTG->y + 5, 40);
	Check (N ("TG menu"), s_Log == "BUS", s_Log);

	// a press that slides off a button does nothing (the steppers act when the press settles, the rest on release)
	Value (0, 127, 50);
	Draw (T);
	pBack = Find (ZoneBack);
	s_Log.clear ();
	Touch (T, pBack->x + 10, pBack->y + 10, pBack->x + pBack->w + 80, pBack->y + 120, 200);
	Check (N ("slid off"), s_Log.empty (), s_Log);

	// noisy readings, as from the XPT2046
	int bx = pBack->x + pBack->w / 2, by = pBack->y + pBack->h / 2;
	const TUIZone *pH = Find (ZoneHome);
	int hx = pH->x + pH->w / 2;
	s_Log.clear ();
	Stream (T, Still (bx, by, 6) + Still (bx + 150, by + 200, 2));		// wild readings at the lift
	Stream (T, Still (bx + 150, by + 200, 1) + Still (bx, by, 6));		// a wild first reading
	Stream (T, Still (hx, by, 1) + Still (bx, by, 6));			// the first reading on the neighbour (Home)
	Stream (T, Still (bx, by, 3) + Still (bx + 200, by + 150, 1) + Still (bx, by, 3));	// one outlier mid-press
	Stream (T, Still (bx, by, 2));						// very short: two readings
	Stream (T, Still (bx, by, 1));						// one reading
	Stream (T, Still (bx - 10, by - 8, 2) + Still (bx + 9, by + 12, 3) + Still (bx + 4, by + 16, 2));	// a sloppy finger
	Check (N ("noisy taps"), s_Log == "BBBBBBB", s_Log);
	s_Log.clear ();
	Stream (T, Still (bx, by, 4) + Still (bx + 150, by + 200, 6));		// really slid off (and held there)
	Check (N ("slid off held"), s_Log.empty (), s_Log);

	// two quick taps with a 40 ms lift between them stay two
	s_Log.clear ();
	Stream (T, Still (bx, by, 8), 40);
	Stream (T, Still (bx, by, 8), 40);
	Check (N ("quick taps"), s_Log == "BB", s_Log);
	pPlus = Find (ZonePlus);
	s_Log.clear ();
	for (int i = 0; i < 5; i++)
	{
		Stream (T, Still (pPlus->x + 20, pPlus->y + 20, 6) + Still (pPlus->x + 90, pPlus->y - 100, 1), 40);
	}
	Check (N ("quick plus"), s_Log == "UUUUU" && s_Screen.nPos == 55, s_Log);

	// a wild reading while dragging the bar does not make the value jump
	Value (0, 127, 64);
	Draw (T);
	{
		const TUILayout &L4 = Render.GetLayout ();
		int x0 = L4.nSliderX + L4.nSliderW / 2, y0 = Find (ZoneSlider)->y + Find (ZoneSlider)->h / 2;
		s_Log.clear ();
		int nMaxPos = 0;
		std::vector<std::pair<int, int>> v = Still (x0, y0, 5) + Still (L4.nSliderX + L4.nSliderW, y0, 1) + Still (x0 + 2, y0, 8);
		for (auto &p : v)
		{
			T.Update (true, p.first, p.second, s_nNow += 8);
			Draw (T);
			nMaxPos = s_Screen.nPos > nMaxPos ? s_Screen.nPos : nMaxPos;
		}
		Stream (T, {}, 160);
		Check (N ("slider outlier"), nMaxPos <= 66 && s_Screen.nPos >= 63 && s_Screen.nPos <= 66, std::to_string (nMaxPos));
	}

	// the busiest value screens, for the overlap check: bar or segments with - / < alt > / OK / +
	Value (0, 127, 64);
	strcpy (s_Screen.AltLabel, "Bank 12");
	s_Screen.bOK = true;
	Draw (T);
	Value (0, 3, 1);
	strcpy (s_Screen.AltLabel, "OP6");
	Draw (T);

	// the voice: prev / next, a swipe left on the name = next
	s_Screen.Clear ();
	s_Screen.Kind = TUIScreen::KindVoice;
	s_Screen.bLeft = s_Screen.bRight = true;
	strcpy (s_Screen.Value, "E.PIANO 1");
	Draw (T);
	const TUIZone *pNext = Find (ZoneNext), *pPrev = Find (ZonePrev), *pName = Find (ZoneCarousel);
	s_Log.clear ();
	Touch (T, pNext->x + 10, pNext->y + 10, pNext->x + 10, pNext->y + 10, 40);
	Touch (T, pPrev->x + 10, pPrev->y + 10, pPrev->x + 10, pPrev->y + 10, 40);
	Check (N ("prev next"), s_Log == "UD", s_Log);
	s_Log.clear ();
	int yn = pName->y + pName->h / 2;
	Touch (T, pName->x + pName->w - 10, yn, pName->x + pName->w - 10 - 2 * nTouch - nTouch / 2, yn, 300);
	Check (N ("carousel"), s_Log == "UU", s_Log);
}

int main (void)
{
	unsigned Sizes[4][2] = { { 480, 320 }, { 320, 480 }, { 320, 240 }, { 240, 320 } };
	for (auto &Size : Sizes)
	{
		Run (Size[0], Size[1]);
	}
	Check ("zones overlap", s_nOverlaps == 0, std::to_string (s_nOverlaps));
	Check ("header gaps", s_nGapFails == 0, std::to_string (s_nGapFails));
	printf ("%d failed\n", s_nFailed);
	return s_nFailed != 0;
}
