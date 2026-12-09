//
// swipegesture.h
//
// Turns finger movement on the touch panel into the events a rotary encoder with a push switch would give.
// No hardware access here, so it can be tested on a PC (test/swipegesture_test.cpp).
//
//   swipe right / left       step up / down (clockwise / counterclockwise); a longer swipe gives more steps
//   hold, then swipe         press-and-turn (changes the tone generator)
//   tap                      switch click (select)
//   hold, then lift          switch long press (back)
//   double tap               switch double click (home)
//
#ifndef _swipegesture_h
#define _swipegesture_h

class CSwipeGesture
{
public:
	enum TEvent
	{
		EventStepUp,
		EventStepDown,
		EventPressAndStepUp,
		EventPressAndStepDown,
		EventSelect,
		EventBack,
		EventHome
	};

	enum TState
	{
		StateIdle,
		StateTouched,
		StateHeld
	};

	typedef void THandler (TEvent Event, void *pParam);

public:
	// nSwipePixels: movement for the first step; nRepeatPixels: for each further one (0 = one step per swipe)
	CSwipeGesture (unsigned nSwipePixels, unsigned nRepeatPixels, unsigned nLongPressMs, unsigned nDoubleTapMs,
		       THandler *pHandler, void *pParam, bool bSwipeOnly = false, unsigned nTapSlopPixels = 0);
	// nTapSlopPixels: a touch that moves this far is neither a tap nor a hold (0 = no limit)
	// bSwipeOnly: a touch that does not swipe gives no event (no select, back or home); hold-then-swipe still works

	// Call often, finger down or not. nX is the finger's position in screen pixels (ignored when bDown is false).
	void Update (bool bDown, int nX, unsigned nNowMs);

	TState GetState (void) const;

private:
	void Emit (TEvent Event);
	void FlushTap (void);

private:
	int m_nSwipePixels;
	int m_nRepeatPixels;
	unsigned m_nLongPressMs;
	unsigned m_nDoubleTapMs;
	THandler *m_pHandler;
	void *m_pParam;

	bool m_bSwipeOnly;
	int m_nTapSlop;
	int m_nMaxMoved;
	bool m_bDown;
	bool m_bHeld;
	unsigned m_nSteps;
	int m_nAnchorX;
	unsigned m_nDownAt;
	bool m_bSecondTap;	// this touch started soon enough after a tap to make a double tap
	bool m_bTapPending;	// a tap waits to see whether a second one follows
	unsigned m_nTapAt;
};

#endif
