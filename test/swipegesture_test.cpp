// PC test for src/swipegesture.cpp:  g++ -Isrc test/swipegesture_test.cpp src/swipegesture.cpp -o swipetest && ./swipetest
#include "swipegesture.h"
#include <stdio.h>
#include <string.h>

static char s_Log[256];
static unsigned s_nNow;
static int s_nFailed;

static void Handler (CSwipeGesture::TEvent Event, void *)
{
	static const char Code[] = "UDudSBH";	// one letter per TEvent
	size_t n = strlen (s_Log);
	s_Log[n] = Code[Event];
	s_Log[n + 1] = 0;
}

// Moves a finger from x0 to x1 in 10 ms steps over nMs, then lifts it.
static void Touch (CSwipeGesture &G, int x0, int x1, unsigned nMs, unsigned nHoldMs = 0)
{
	for (unsigned t = 0; t <= nHoldMs; t += 10) G.Update (true, x0, s_nNow += 10);
	for (unsigned t = 0; t <= nMs; t += 10) G.Update (true, x0 + (x1 - x0) * (int) t / (int) nMs, s_nNow += 10);
	G.Update (false, 0, s_nNow += 10);
}

static void Wait (CSwipeGesture &G, unsigned nMs)
{
	for (unsigned t = 0; t < nMs; t += 10) G.Update (false, 0, s_nNow += 10);
}

static void Check (const char *pName, const char *pWant)
{
	if (strcmp (s_Log, pWant) != 0)
	{
		printf ("FAIL %s: got \"%s\", want \"%s\"\n", pName, s_Log, pWant);
		s_nFailed++;
	}
	s_Log[0] = 0;
}

int main (void)
{
	CSwipeGesture G (40, 80, 400, 300, Handler, 0);

	Touch (G, 100, 170, 100); Wait (G, 500);	Check ("short swipe right", "U");
	Touch (G, 300, 230, 100); Wait (G, 500);	Check ("short swipe left", "D");
	Touch (G, 40, 440, 300); Wait (G, 500);		Check ("long swipe right", "UUUUU");
	Touch (G, 200, 205, 50); Wait (G, 100);		Check ("tap waits for a second", "");
	Wait (G, 400);					Check ("tap", "S");
	Touch (G, 200, 200, 50); Wait (G, 100); Touch (G, 200, 200, 50); Wait (G, 500); Check ("double tap", "H");
	Touch (G, 200, 200, 600); Wait (G, 500);	Check ("hold", "B");
	Touch (G, 100, 170, 100, 600); Wait (G, 500);	Check ("hold and swipe right", "u");
	Touch (G, 300, 230, 100, 600); Wait (G, 500);	Check ("hold and swipe left", "d");
	Touch (G, 200, 200, 50); Wait (G, 100); Touch (G, 100, 170, 100); Wait (G, 500); Check ("tap then swipe", "SU");
	Touch (G, 200, 200, 50); Wait (G, 100); Touch (G, 200, 200, 600); Wait (G, 500); Check ("tap then hold", "SB");
	Touch (G, 200, 230, 100); Wait (G, 500);	Check ("small wobble is a tap", "S");

	{
		CSwipeGesture S (40, 80, 400, 300, Handler, 0, true);
		Touch (S, 100, 170, 100); Wait (S, 500);	Check ("swipe-only: swipe", "U");
		Touch (S, 200, 200, 50); Wait (S, 500);	Check ("swipe-only: tap is ignored", "");
		Touch (S, 200, 200, 50); Wait (S, 100); Touch (S, 200, 200, 50); Wait (S, 500); Check ("swipe-only: double tap is ignored", "");
		Touch (S, 200, 200, 600); Wait (S, 500);	Check ("swipe-only: hold is ignored", "");
		Touch (S, 100, 170, 100, 600); Wait (S, 500); Check ("swipe-only: hold and swipe", "u");
	}

	{
		CSwipeGesture T (100000, 0, 400, 300, Handler, 0, false, 40);	// the top part of the panel
		Touch (T, 100, 300, 250); Wait (T, 500);	Check ("top: a drag is not a tap", "");
		Touch (T, 100, 125, 100); Wait (T, 500);	Check ("top: a wobble is a tap", "S");
		Touch (T, 100, 300, 250, 600); Wait (T, 500);	Check ("top: a drag is not a hold", "");
		Touch (T, 200, 200, 600); Wait (T, 500);	Check ("top: hold is back", "B");
	}

	printf ("%d failed\n", s_nFailed);
	return s_nFailed != 0;
}
