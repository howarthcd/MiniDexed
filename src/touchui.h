//
// touchui.h
//
// Turns touches on the TFT screen into the menu's events, by what is under the finger (the zones CUIRender drew,
// uiscreen.h). No hardware here: test/touchui_test.cpp runs it on a PC.
//
//   Header: back, home; the TG badge cycles the tone generator (press-and-step, or back-step-select in its menu).
//   List: a tap on a row selects it (steps to it, then select); a swipe on the rows, however short, does nothing.
//         Up / down buttons in the right-hand column move the selection (held: repeat). The scroller (the
//         right-hand column): a drag moves through the list, a tap above / below the thumb pages.
//   Value: - and + (a tap: one step; held: repeat, faster the longer on a wide range), the bar follows the finger, a segment is chosen by a tap; OK = select;
//         the alternate buttons (operator, performance bank, cursor) are press-and-step.
//   Voice: previous / next (held: repeat), a sideways swipe on the name steps (left = next).
// The touch panel is noisy (the first readings settle, the last ones before a lift go wild, one may jump anywhere), so:
// the zone and anchor come from the median of the first three readings; a touch only counts as moved (off a button, or
// a drag) after three readings in a row outside (one back inside starts the count again); a move seen only in the last
// readings before the lift does not cancel a tap; a single reading that jumps far is ignored until the next confirms it.
// Buttons act when the finger is lifted, except the steppers (- / +, Prev / Next, the alternate one), which act as soon
// as the press has settled and repeat when held. Steps toward a target (the bar, the scroller) go out a few per
// Update(), so a long way never floods the menu.
//
#ifndef _touchui_h
#define _touchui_h

#include "uiscreen.h"
#include "swipegesture.h"		// the events and the handler type

class CTouchUI
{
public:
	typedef CSwipeGesture::TEvent TEvent;
	typedef CSwipeGesture::THandler THandler;

	CTouchUI (THandler *pHandler, void *pParam);

	// nSlop: movement in pixels that makes a touch a drag; nSwipeStep: pixels per step of a sideways swipe on the voice
	void SetMetrics (int nSlop, int nSwipeStep, unsigned nHoldMs, unsigned nRepeatMs);

	void SetLayout (const TUILayout &rLayout);	// the zones as drawn
	void SetScreen (const TUIScreen *pScreen);	// the menu's latest screen (it changes with the events sent)

	// call every few milliseconds, finger down or not; x, y in screen pixels as shown
	void Update (bool bDown, int x, int y, unsigned nMs);

	int GetPressKind (void) const;			// what to draw as pressed (TUIZoneKind)
	int GetPressParam (void) const;

private:
	void Emit (TEvent Event, unsigned nCount = 1);
	void Settle (void);				// the anchor and zone from the first readings
	bool TapZone (int Kind) const;			// acts on a tap (else: a drag zone)
	void Release (void);
	void SetTarget (int nTarget);
	void StepToValue (unsigned nMax);		// toward m_nTarget (the bar, a segment)
	void StepToItem (int nItem, unsigned nMax);	// the list's selection
	void CycleTG (void);
	bool Repeats (int Kind) const;
	void RepeatStep (void);
	unsigned HeldStep (void) const;			// how far - / + go per repeat

private:
	THandler *m_pHandler;
	void *m_pParam;
	int m_nSlop, m_nSwipeStep;
	unsigned m_nHoldMs, m_nRepeatMs;

	TUILayout m_Layout;
	const TUIScreen *m_pScreen;

	bool m_bDown;
	TUIZone m_Zone;			// where the finger went down (Kind may change: a row becomes a drag)
	int m_x0, m_y0, m_x, m_y;
	unsigned m_nDownMs, m_nNextRepeat;
	bool m_bMoved, m_bRepeating, m_bThumb;
	static const unsigned SettleSamples = 3;	// readings for the anchor
	static const unsigned MoveSamples = 3;		// readings in a row outside before it counts as moved
	static const unsigned LiftGrace = 2;		// a move made in this many last readings does not cancel a tap
	unsigned m_nSamples;		// readings in this touch
	int m_SettleX[SettleSamples], m_SettleY[SettleSamples];
	bool m_bSettled;
	bool m_bActed;			// a stepper has stepped for this press
	unsigned m_nRepeats;		// repeats made while held
	unsigned m_nOutside;		// readings in a row outside
	unsigned m_nMovedAt;		// the reading that made it moved
	int m_xa, m_ya;			// the last accepted position (single wild jumps left out)
	bool m_bCandidate;		// a far jump waiting for the next reading to confirm it
	int m_xc, m_yc;
	int m_nDragDone;		// steps sent for this drag
	int m_nThumbGrab;		// the finger's place on the thumb

	bool m_bTarget;			// stepping toward m_nTarget
	int m_nTarget;
	char m_TargetTitle[TUIScreen::TextLength];	// on this parameter (not another one the menu went to)
	int m_nIncrement;		// the size of the last step seen
};

#endif
