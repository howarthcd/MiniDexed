//
// uiscreen.h
//
// What a menu screen shows, in parts, for graphic displays (the TFT touch panel): CUIMenu::Describe() fills it in next
// to the two text lines it writes for character displays. No hardware here, so the renderer (uirender.*) can be built
// and previewed on a PC (test/ui_preview.cpp).
//
#ifndef _uiscreen_h
#define _uiscreen_h

#include <string.h>

struct TUIScreen
{
	enum TKind
	{
		KindText,		// a message: Title and Value (also the boot text and anything outside the menu)
		KindList,		// a menu: Items, Selected
		KindValue,		// a parameter: Title, Value, optionally a range (bar or segments) and Sub
		KindVoice		// the voice: Bank:Voice numbers, Sub = bank name, Value = voice name
	};

	static const unsigned MaxCrumbs = 4;
	static const unsigned MaxItems = 40;
	static const unsigned NameLength = 24;
	static const unsigned TextLength = 48;

	TKind Kind;

	unsigned nCrumbs;			// the breadcrumb, outermost first (the tone generator is left out: see nTG)
	char Crumbs[MaxCrumbs][NameLength];

	int nTG;				// 0-based, -1 = none
	char Title[TextLength];			// the parameter's or message's name
	char Value[TextLength];			// the value as text (voice name for KindVoice)
	char Sub[TextLength];			// a second line (bank name), may be empty

	bool bLeft, bRight;			// a step down / up is possible

	bool bRange;				// KindValue: nMin..nMax with nPos; centred = bipolar around nCentre
	int nMin, nMax, nPos;
	bool bCentred;
	int nCentre;

	unsigned nBank, nVoice;			// KindVoice: 1-based

	unsigned nItems, nSelected;		// KindList
	char Items[MaxItems][NameLength];
	bool bSubmenu[MaxItems];		// the item opens a menu (shows a chevron)

	// what the touch screen offers besides stepping (the menu's events: see touchui.h)
	enum TTGCycle
	{
		TGCycleNone,			// the badge only shows the tone generator
		TGCyclePressStep,		// press-and-step changes it (the editors)
		TGCycleMenu			// back, step, select (the tone generator's own menu)
	};
	bool bBack;				// back does something (not at the top)
	bool bHome;				// home does something (not there already)
	unsigned nTGs;				// tone generators in use
	int nTGCycle;				// TTGCycle
	bool bOK;				// select does something here (load, save, confirm)
	char AltLabel[NameLength];		// press-and-step does something else here (operator, bank, cursor)

	void Clear (void)
	{
		memset (this, 0, sizeof *this);
		nTG = -1;
	}

	static void Copy (char *pTo, const char *pFrom, unsigned nSize)
	{
		if (pFrom == 0)
		{
			pFrom = "";
		}
		strncpy (pTo, pFrom, nSize - 1);
		pTo[nSize - 1] = '\0';
	}

	void AddCrumb (const char *pName)
	{
		if (pName == 0 || *pName == '\0')
		{
			return;
		}
		if (nCrumbs == MaxCrumbs)			// keep the innermost ones
		{
			memmove (Crumbs[0], Crumbs[1], sizeof Crumbs[0] * (MaxCrumbs - 1));
			nCrumbs--;
		}
		Copy (Crumbs[nCrumbs++], pName, NameLength);
	}
};

// The touch areas of a screen as drawn (CUIRender fills it in, CTouchUI reads it), in screen pixels as shown.
enum TUIZoneKind
{
	ZoneNone,
	ZoneBack, ZoneHome, ZoneTG,		// the header's buttons
	ZoneList,				// (not used: a drag on the rows does nothing)
	ZoneRow,				// Param = the item
	ZoneScroller,				// the list's right-hand column: a drag moves through the list, a tap above or below
						// the thumb pages
	ZoneMinus, ZonePlus,			// step down / up (held: repeats)
	ZoneSlider,				// the bar: the finger sets the value
	ZoneSegment,				// Param = the value
	ZonePrev, ZoneNext,			// the voice: step down / up (held: repeats)
	ZoneCarousel,				// the voice's name: a sideways swipe steps
	ZoneOK,					// select
	ZoneAltDown, ZoneAltUp,			// press-and-step down / up (held: repeats)
	ZoneListUp, ZoneListDown		// the list's buttons: the selection one up / down (held: repeats)
};

struct TUIZone
{
	int Kind;
	int x, y, w, h;
	int Param;
};

struct TUILayout
{
	static const unsigned MaxZones = 64;
	unsigned nZones;
	TUIZone Zones[MaxZones];
	int nListFirst, nListRows;		// the rows shown, for the scroller
	int nThumbY, nThumbH;			// the scroller's thumb
	int nTrackY, nTrackH;			// where the thumb runs (ZoneScroller is the whole column)
	int nSliderX, nSliderW;			// the bar's ends (ZoneSlider is taller and wider, for the finger)

	void Clear (void) { memset (this, 0, sizeof *this); }
	void Add (int Kind, int x, int y, int w, int h, int Param = 0)
	{
		if (nZones < MaxZones)
		{
			TUIZone &Z = Zones[nZones++];
			Z.Kind = Kind; Z.x = x; Z.y = y; Z.w = w; Z.h = h; Z.Param = Param;
		}
	}
	const TUIZone *Find (int x, int y) const		// the last added one wins (rows lie on the list's area)
	{
		for (unsigned i = nZones; i-- > 0; )
		{
			const TUIZone &Z = Zones[i];
			if (x >= Z.x && x < Z.x + Z.w && y >= Z.y && y < Z.y + Z.h)
			{
				return &Z;
			}
		}
		return 0;
	}
};

// Things outside the menu that the screen shows: touch feedback, WiFi and the clock.
struct TUIStatus
{
	enum TWifi { WifiNone, WifiJoining, WifiUp };

	int nWifi;
	bool bClock;					// the time is known
	unsigned nHour, nMinute;
	int nPressKind;					// the zone under the finger (TUIZoneKind; ZoneNone: no touch)
	int nPressParam;

	bool Pressed (int Kind, int Param = 0) const { return nPressKind == Kind && nPressParam == Param; }

	bool operator== (const TUIStatus &r) const
	{
		return    nWifi == r.nWifi && bClock == r.bClock && nHour == r.nHour && nMinute == r.nMinute
		       && nPressKind == r.nPressKind && nPressParam == r.nPressParam;
	}
	bool operator!= (const TUIStatus &r) const { return !(*this == r); }
};

#endif
