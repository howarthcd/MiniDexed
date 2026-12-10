//
// ui_preview.cpp
//
// Renders the TFT screen's layouts on a PC, for every panel size and orientation, as PPM pictures (test/ui_preview.py
// turns them into PNGs), some with a control drawn pressed, and each once more with its touch zones outlined ("-zones").
// Build: g++ -O2 -Isrc test/ui_preview.cpp src/uirender.cpp src/uifonts.cpp -o ui_preview
//
#include "uirender.h"
#include <stdio.h>
#include <string.h>
#include <vector>
#include <string>

static void Save (const char *pPath, const uint16_t *pFrame, unsigned w, unsigned h)
{
	FILE *f = fopen (pPath, "wb");
	if (f == 0)
	{
		perror (pPath);
		return;
	}
	fprintf (f, "P6\n%u %u\n255\n", w, h);
	for (unsigned i = 0; i < w * h; i++)
	{
		uint16_t v = pFrame[i];
		unsigned r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
		unsigned char px[3] = { (unsigned char) ((r << 3) | (r >> 2)), (unsigned char) ((g << 2) | (g >> 4)),
					(unsigned char) ((b << 3) | (b >> 2)) };
		fwrite (px, 1, 3, f);
	}
	fclose (f);
}

// what Describe () sets for the touch controls, as in a menu below the top with eight tone generators
static void Touch (TUIScreen &S, int nTGCycle = TUIScreen::TGCycleNone)
{
	S.bBack = S.bHome = true;
	S.nTGs = 8;
	S.nTGCycle = nTGCycle;
}

static TUIScreen Home (void)
{
	TUIScreen S;
	S.Clear ();
	S.nTGs = 8;
	S.Kind = TUIScreen::KindList;
	const char *Items[] = { "TG1", "TG2", "TG3", "TG4", "TG5", "TG6", "TG7", "TG8", "Effects", "Master Volume", "Performance" };
	for (const char *p : Items)
	{
		S.bSubmenu[S.nItems] = strcmp (p, "Master Volume") != 0;
		TUIScreen::Copy (S.Items[S.nItems++], p, TUIScreen::NameLength);
	}
	S.nSelected = 0;
	return S;
}

static TUIScreen HomeScroll (void)
{
	TUIScreen S = Home ();
	S.nSelected = 7;
	return S;
}

static TUIScreen TGMenu (void)
{
	TUIScreen S;
	S.Clear ();
	S.Kind = TUIScreen::KindList;
	S.nTG = 0;
	const char *Items[] = { "Voice", "Bank", "Volume", "Pan", "Reverb-Send", "Detune", "Cutoff", "Resonance", "Pitch Bend",
				"Portamento", "Poly/Mono", "Modulation", "Channel", "Edit Voice" };
	for (const char *p : Items)
	{
		S.bSubmenu[S.nItems] = !strcmp (p, "Pitch Bend") || !strcmp (p, "Portamento") || !strcmp (p, "Modulation")
				    || !strcmp (p, "Edit Voice");
		TUIScreen::Copy (S.Items[S.nItems++], p, TUIScreen::NameLength);
	}
	S.nSelected = 2;
	Touch (S, TUIScreen::TGCycleMenu);
	return S;
}

static TUIScreen Volume (void)
{
	TUIScreen S;
	S.Clear ();
	S.Kind = TUIScreen::KindValue;
	S.nTG = 0;
	S.AddCrumb ("Volume");
	strcpy (S.Title, "Volume");
	strcpy (S.Value, "100");
	S.bRange = true; S.nMin = 0; S.nMax = 127; S.nPos = 100;
	S.bLeft = S.bRight = true;
	Touch (S, TUIScreen::TGCyclePressStep);
	return S;
}

static TUIScreen Pan (void)
{
	TUIScreen S = Volume ();
	S.nTG = 2;
	strcpy (S.Crumbs[0], "Pan");
	strcpy (S.Title, "Pan");
	strcpy (S.Value, "L 18");
	S.nPos = 46; S.bCentred = true; S.nCentre = 64;
	return S;
}

static TUIScreen Waveform (void)
{
	TUIScreen S;
	S.Clear ();
	S.Kind = TUIScreen::KindValue;
	S.nTG = 0;
	S.AddCrumb ("Edit Voice");
	S.AddCrumb ("LFO Wave");
	strcpy (S.Title, "LFO Wave");
	strcpy (S.Value, "Sine");
	S.bRange = true; S.nMin = 0; S.nMax = 5; S.nPos = 4;
	S.bLeft = S.bRight = true;
	Touch (S, TUIScreen::TGCyclePressStep);
	return S;
}

static TUIScreen OpLevel (void)
{
	TUIScreen S;
	S.Clear ();
	S.Kind = TUIScreen::KindValue;
	S.nTG = 11;
	S.AddCrumb ("Edit Voice");
	S.AddCrumb ("OP1");
	S.AddCrumb ("Output Level");
	strcpy (S.Title, "Output Level");
	strcpy (S.Value, "99");
	S.bRange = true; S.nMin = 0; S.nMax = 99; S.nPos = 99;
	S.bLeft = true; S.bRight = false;
	Touch (S);
	S.nTGs = 16;
	strcpy (S.AltLabel, "OP1");
	return S;
}

static TUIScreen Voice (void)
{
	TUIScreen S;
	S.Clear ();
	S.Kind = TUIScreen::KindVoice;
	S.nTG = 0;
	S.AddCrumb ("Voice");
	strcpy (S.Title, "Voice");
	strcpy (S.Value, "E.PIANO 1 ");
	strcpy (S.Sub, "ROM1A");
	S.nBank = 1; S.nVoice = 11;
	S.bLeft = S.bRight = true;
	Touch (S, TUIScreen::TGCyclePressStep);
	return S;
}

static TUIScreen VoiceLong (void)
{
	TUIScreen S = Voice ();
	strcpy (S.Value, "WWWWWWWWWW");
	strcpy (S.Sub, "dx7_factory_rom4b_brass_and_more");
	S.nBank = 128; S.nVoice = 32;
	S.bRight = false;
	return S;
}

static TUIScreen Bank (void)
{
	TUIScreen S;
	S.Clear ();
	S.Kind = TUIScreen::KindValue;
	S.nTG = 1;
	strcpy (S.Title, "Bank");
	strcpy (S.Value, "rom2a");
	strcpy (S.Sub, "Bank 002");
	S.bLeft = S.bRight = true;
	Touch (S, TUIScreen::TGCyclePressStep);
	return S;
}

static TUIScreen Performance (void)
{
	TUIScreen S;
	S.Clear ();
	S.Kind = TUIScreen::KindValue;
	S.AddCrumb ("Performance");
	strcpy (S.Title, "Load");
	strcpy (S.Value, "Strings and Pads");
	strcpy (S.Sub, "0003");
	S.bLeft = S.bRight = true;
	Touch (S);
	strcpy (S.AltLabel, "Bank 1");
	S.bOK = true;
	return S;
}

static TUIScreen NewName (void)
{
	TUIScreen S;
	S.Clear ();
	S.Kind = TUIScreen::KindValue;
	S.AddCrumb ("Performance");
	S.AddCrumb ("Save");
	strcpy (S.Title, "New");
	strcpy (S.Value, "[S]trings");
	S.bLeft = S.bRight = true;
	Touch (S);
	strcpy (S.AltLabel, "Cursor");
	S.bOK = true;
	return S;
}

static TUIScreen Boot (void)
{
	TUIScreen S;
	S.Clear ();
	S.Kind = TUIScreen::KindText;
	strcpy (S.Title, "MiniDexed");
	strcpy (S.Value, "Loading...");
	return S;
}

static TUIScreen Ip (void)
{
	TUIScreen S;
	S.Clear ();
	S.Kind = TUIScreen::KindText;
	strcpy (S.Title, "TG1");
	strcpy (S.Value, "192.168.1.250");
	return S;
}

int main (int argc, char **argv)
{
	const char *pDir = argc > 1 ? argv[1] : ".";
	// each screen, and what is drawn pressed on it (as if a finger were there)
	struct { const char *pName; TUIScreen (*pMake) (void); int nPress; int nParam; } Screens[] =
	{
		{ "home", Home, ZoneNone, 0 }, { "homescroll", HomeScroll, ZoneListDown, 0 },
		{ "tgmenu", TGMenu, ZoneRow, 4 }, { "volume", Volume, ZonePlus, 0 }, { "pan", Pan, ZoneSlider, 0 },
		{ "lfowave", Waveform, ZoneSegment, 2 }, { "oplevel", OpLevel, ZoneAltUp, 0 }, { "voice", Voice, ZoneNext, 0 },
		{ "voicelong", VoiceLong, ZoneCarousel, 0 }, { "boot", Boot, ZoneNone, 0 }, { "ip", Ip, ZoneNone, 0 },
		{ "bank", Bank, ZoneTG, 0 }, { "performance", Performance, ZoneNone, 0 }, { "newname", NewName, ZoneBack, 0 },
	};
	unsigned Sizes[4][2] = { { 480, 320 }, { 320, 480 }, { 320, 240 }, { 240, 320 } };
	for (auto &Size : Sizes)
	{
		unsigned w = Size[0], h = Size[1];
		std::vector<uint16_t> Frame (w * h);
		CUIRender Render (Frame.data (), w, h);
		unsigned n = 0;
		for (auto &Scr : Screens)
		{
			TUIStatus Status;
			memset (&Status, 0, sizeof Status);
			Status.nWifi = TUIStatus::WifiUp;
			Status.bClock = true;
			Status.nHour = 21;
			Status.nMinute = 7;
			Status.nPressKind = Scr.nPress;
			Status.nPressParam = Scr.nParam;
			if (!strcmp (Scr.pName, "boot"))
			{
				Status.nWifi = TUIStatus::WifiJoining;
				Status.bClock = false;
			}
			Render.Render (Scr.pMake (), Status);
			char Path[512];
			snprintf (Path, sizeof Path, "%s/%ux%u_%02u_%s.ppm", pDir, w, h, n, Scr.pName);
			Save (Path, Frame.data (), w, h);

			// the touch zones: an outline each (rows and segments in another colour than the rest)
			const TUILayout &L = Render.GetLayout ();
			for (unsigned i = 0; i < L.nZones; i++)
			{
				const TUIZone &Z = L.Zones[i];
				uint16_t c = Z.Kind == ZoneRow || Z.Kind == ZoneSegment ? 0xFFE0 : Z.Kind == ZoneList ? 0x07E0 : 0xF81F;
				for (int x = Z.x; x < Z.x + Z.w; x++)
				{
					for (int y : { Z.y, Z.y + Z.h - 1 })
					{
						if (x >= 0 && x < (int) w && y >= 0 && y < (int) h) Frame[y * w + x] = c;
					}
				}
				for (int y = Z.y; y < Z.y + Z.h; y++)
				{
					for (int x : { Z.x, Z.x + Z.w - 1 })
					{
						if (x >= 0 && x < (int) w && y >= 0 && y < (int) h) Frame[y * w + x] = c;
					}
				}
			}
			snprintf (Path, sizeof Path, "%s/%ux%u_%02u_%s-zones.ppm", pDir, w, h, n++, Scr.pName);
			Save (Path, Frame.data (), w, h);
		}
	}
	return 0;
}
