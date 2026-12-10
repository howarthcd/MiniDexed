//
// touchui.cpp
//
// See touchui.h.
//
#include "touchui.h"

#define MAX_STEPS_PER_UPDATE	6	// toward a target (the bar, the scroller); a list tap may send more (at most the items)

CTouchUI::CTouchUI (THandler *pHandler, void *pParam)
:	m_pHandler (pHandler),
	m_pParam (pParam),
	m_nSlop (12),
	m_nSwipeStep (60),
	m_nHoldMs (450),
	m_nRepeatMs (110),
	m_pScreen (0),
	m_bDown (false),
	m_x0 (0), m_y0 (0), m_x (0), m_y (0),
	m_nDownMs (0), m_nNextRepeat (0),
	m_bMoved (false), m_bRepeating (false), m_bThumb (false),
	m_nSamples (0), m_bSettled (false), m_bActed (false), m_nRepeats (0), m_nOutside (0), m_nMovedAt (0),
	m_xa (0), m_ya (0), m_bCandidate (false), m_xc (0), m_yc (0),
	m_nDragDone (0),
	m_nThumbGrab (0),
	m_bTarget (false),
	m_nTarget (0),
	m_nIncrement (1)
{
	m_TargetTitle[0] = '\0';
	m_Layout.Clear ();
	m_Zone.Kind = ZoneNone;
}

void CTouchUI::SetMetrics (int nSlop, int nSwipeStep, unsigned nHoldMs, unsigned nRepeatMs)
{
	m_nSlop = nSlop > 2 ? nSlop : 2;
	m_nSwipeStep = nSwipeStep > 8 ? nSwipeStep : 8;
	m_nHoldMs = nHoldMs;
	m_nRepeatMs = nRepeatMs > 20 ? nRepeatMs : 20;
}

void CTouchUI::SetLayout (const TUILayout &rLayout)
{
	m_Layout = rLayout;
}

void CTouchUI::SetScreen (const TUIScreen *pScreen)
{
	m_pScreen = pScreen;
}

int CTouchUI::GetPressKind (void) const
{
	if (!m_bDown)
	{
		return ZoneNone;
	}
	switch (m_Zone.Kind)
	{
	case ZoneList:
	case ZoneCarousel:
		return m_bMoved ? m_Zone.Kind : ZoneNone;
	case ZoneScroller:
		return m_bThumb ? ZoneScroller : ZoneNone;
	default:
		return m_bMoved && m_Zone.Kind != ZoneSlider ? ZoneNone : m_Zone.Kind;
	}
}

int CTouchUI::GetPressParam (void) const
{
	return GetPressKind () == m_Zone.Kind ? m_Zone.Param : 0;
}

void CTouchUI::Emit (TEvent Event, unsigned nCount)
{
	while (nCount-- > 0 && m_pHandler != 0)
	{
		(*m_pHandler) (Event, m_pParam);
	}
}

bool CTouchUI::Repeats (int Kind) const
{
	return    Kind == ZoneMinus || Kind == ZonePlus || Kind == ZonePrev || Kind == ZoneNext
	       || Kind == ZoneAltDown || Kind == ZoneAltUp || Kind == ZoneListUp || Kind == ZoneListDown;
}

void CTouchUI::RepeatStep (void)
{
	switch (m_Zone.Kind)
	{
	case ZoneMinus:
	case ZonePrev:		Emit (CSwipeGesture::EventStepDown, HeldStep ());	break;
	case ZonePlus:
	case ZoneNext:		Emit (CSwipeGesture::EventStepUp, HeldStep ());	break;
	case ZoneAltDown:	Emit (CSwipeGesture::EventPressAndStepDown);	break;
	case ZoneAltUp:		Emit (CSwipeGesture::EventPressAndStepUp);	break;
	case ZoneListUp:					// toward the top of the list, and
	case ZoneListDown:					// toward the bottom, stopping at the ends
		if (m_pScreen != 0)
		{
			StepToItem ((int) m_pScreen->nSelected + (m_Zone.Kind == ZoneListUp ? -1 : 1), 1);
		}
		break;
	default:		break;
	}
}

// 1 for a tap and the first repeats; then 2, then 5, for a - / + on a range wide enough to need it.
unsigned CTouchUI::HeldStep (void) const
{
	if (   (m_Zone.Kind != ZoneMinus && m_Zone.Kind != ZonePlus) || m_pScreen == 0 || !m_pScreen->bRange
	    || m_pScreen->nMax - m_pScreen->nMin < 30)
	{
		return 1;
	}
	return m_nRepeats < 8 ? 1 : m_nRepeats < 20 ? 2 : 5;
}

// Steps the list's selection toward nItem (no wrap-around: the main menu would wrap).
void CTouchUI::StepToItem (int nItem, unsigned nMax)
{
	if (m_pScreen == 0 || m_pScreen->Kind != TUIScreen::KindList || m_pScreen->nItems == 0)
	{
		return;
	}
	int nLast = (int) m_pScreen->nItems - 1;
	nItem = nItem < 0 ? 0 : nItem > nLast ? nLast : nItem;
	for (unsigned i = 0; i < nMax; i++)
	{
		int nSel = (int) m_pScreen->nSelected;
		if (nSel == nItem)
		{
			break;
		}
		Emit (nSel < nItem ? CSwipeGesture::EventStepUp : CSwipeGesture::EventStepDown);
		if ((int) m_pScreen->nSelected == nSel)
		{
			break;				// it did not move
		}
	}
}

void CTouchUI::SetTarget (int nTarget)
{
	if (m_pScreen == 0)
	{
		return;
	}
	if (!m_bTarget || strcmp (m_TargetTitle, m_pScreen->Title) != 0)
	{
		m_nIncrement = 1;
		TUIScreen::Copy (m_TargetTitle, m_pScreen->Title, sizeof m_TargetTitle);
	}
	m_bTarget = true;
	m_nTarget = nTarget;
}

// Steps the value toward m_nTarget. The step size is learnt as it goes; a target within half a step counts as reached,
// so a finger resting between two steps does not make the value flicker.
void CTouchUI::StepToValue (unsigned nMax)
{
	if (   !m_bTarget || m_pScreen == 0 || m_pScreen->Kind != TUIScreen::KindValue || !m_pScreen->bRange
	    || strcmp (m_TargetTitle, m_pScreen->Title) != 0)
	{
		m_bTarget = false;
		return;
	}
	for (unsigned i = 0; i < nMax; i++)
	{
		int nPos = m_pScreen->nPos;
		int nDiff = m_nTarget - nPos;
		if (2 * (nDiff < 0 ? -nDiff : nDiff) <= m_nIncrement || nDiff == 0)
		{
			m_bTarget = m_bDown;		// reached; keep following the finger while it is down
			return;
		}
		Emit (nDiff > 0 ? CSwipeGesture::EventStepUp : CSwipeGesture::EventStepDown);
		int nStep = m_pScreen->nPos - nPos;
		nStep = nStep < 0 ? -nStep : nStep;
		if (nStep == 0)
		{
			m_bTarget = m_bDown;		// at the end of the range
			return;
		}
		m_nIncrement = nStep;
	}
}

void CTouchUI::CycleTG (void)
{
	if (m_pScreen == 0 || m_pScreen->nTG < 0 || m_pScreen->nTGs < 2)
	{
		return;
	}
	bool bLast = m_pScreen->nTG + 1 >= (int) m_pScreen->nTGs;
	unsigned nBack = m_pScreen->nTGs - 1;		// from the last one back to the first
	switch (m_pScreen->nTGCycle)
	{
	case TUIScreen::TGCyclePressStep:
		if (bLast)
		{
			Emit (CSwipeGesture::EventPressAndStepDown, nBack);
		}
		else
		{
			Emit (CSwipeGesture::EventPressAndStepUp);
		}
		break;

	case TUIScreen::TGCycleMenu:		// up to the main menu, along, and in again
		Emit (CSwipeGesture::EventBack);
		if (bLast)
		{
			Emit (CSwipeGesture::EventStepDown, nBack);
		}
		else
		{
			Emit (CSwipeGesture::EventStepUp);
		}
		Emit (CSwipeGesture::EventSelect);
		break;

	default:
		break;
	}
}

bool CTouchUI::TapZone (int Kind) const
{
	return Kind != ZoneScroller && Kind != ZoneSlider && Kind != ZoneCarousel && Kind != ZoneNone && Kind != ZoneList;
}

static int Median3 (const int *p, unsigned n)
{
	if (n < 3)
	{
		return p[n - 1];			// one or two: the later reading (the pressure has built up)
	}
	int a = p[0], b = p[1], c = p[2];
	return a > b ? (b > c ? b : a > c ? c : a) : (a > c ? a : b > c ? c : b);
}

// The anchor is the median of the first readings, and the zone is the one under it (not under the first reading,
// which may be wild).
void CTouchUI::Settle (void)
{
	unsigned n = m_nSamples < SettleSamples ? m_nSamples : SettleSamples;
	m_x0 = m_xa = Median3 (m_SettleX, n);
	m_y0 = m_ya = Median3 (m_SettleY, n);
	m_bSettled = true;
	m_bCandidate = false;
	const TUIZone *pZone = m_Layout.Find (m_x0, m_y0);
	if (pZone != 0)
	{
		m_Zone = *pZone;
	}
	else
	{
		m_Zone.Kind = ZoneNone;
	}
	m_bThumb = false;
	if (m_Zone.Kind == ZoneScroller && m_y0 >= m_Layout.nThumbY && m_y0 < m_Layout.nThumbY + m_Layout.nThumbH)
	{
		m_bThumb = true;
		m_nThumbGrab = m_y0 - m_Layout.nThumbY;
	}
	if (Repeats (m_Zone.Kind) && !m_bActed)		// a stepper steps at once
	{
		RepeatStep ();
		m_bActed = true;
	}
}

void CTouchUI::Release (void)
{
	if (!m_bSettled)				// a very short touch
	{
		Settle ();
	}
	bool bLateMove = m_bMoved && TapZone (m_Zone.Kind) && m_nSamples - m_nMovedAt < LiftGrace;	// lift jitter
	if ((!m_bMoved || bLateMove) && !m_bRepeating)		// a tap
	{
		switch (m_Zone.Kind)
		{
		case ZoneBack:		Emit (CSwipeGesture::EventBack);	break;
		case ZoneHome:		Emit (CSwipeGesture::EventHome);	break;
		case ZoneTG:		CycleTG ();				break;
		case ZoneOK:		Emit (CSwipeGesture::EventSelect);	break;

		case ZoneRow:
			if (m_pScreen != 0 && m_Zone.Param < (int) m_pScreen->nItems)
			{
				StepToItem (m_Zone.Param, TUIScreen::MaxItems);
				if ((int) m_pScreen->nSelected == m_Zone.Param)
				{
					Emit (CSwipeGesture::EventSelect);
				}
			}
			break;

		case ZoneScroller:
			if (!m_bThumb && m_pScreen != 0)	// a page up or down
			{
				int nPage = m_Layout.nListRows > 1 ? m_Layout.nListRows - 1 : 1;
				int nSel = (int) m_pScreen->nSelected;
				StepToItem (m_y0 < m_Layout.nThumbY ? nSel - nPage : nSel + nPage, TUIScreen::MaxItems);
			}
			break;

		case ZoneSegment:
			SetTarget (m_Zone.Param);
			break;

		default:
			if (Repeats (m_Zone.Kind) && !m_bActed)
			{
				RepeatStep ();
			}
			break;
		}
	}
	m_bDown = false;
	m_bThumb = false;
	m_Zone.Kind = ZoneNone;
}

void CTouchUI::Update (bool bDown, int x, int y, unsigned nMs)
{
	if (!bDown)
	{
		if (m_bDown)
		{
			Release ();
		}
		StepToValue (MAX_STEPS_PER_UPDATE);	// a segment's or the bar's last target
		return;
	}

	if (!m_bDown)					// the finger went down
	{
		m_bDown = true;
		m_x0 = m_xa = x;
		m_y0 = m_ya = y;
		m_nDownMs = nMs;
		m_bMoved = m_bRepeating = m_bThumb = m_bActed = m_bSettled = m_bCandidate = false;
		m_nDragDone = 0;
		m_nRepeats = 0;
		m_nSamples = 0;
		m_nOutside = 0;
		m_nMovedAt = 0;
		const TUIZone *pZone = m_Layout.Find (x, y);	// for the highlight until the touch has settled
		if (pZone != 0)
		{
			m_Zone = *pZone;
		}
		else
		{
			m_Zone.Kind = ZoneNone;
		}
		m_bTarget = false;			// a new touch stops what the last one started
	}
	m_x = x;
	m_y = y;
	m_nSamples++;

	if (!m_bSettled)
	{
		m_SettleX[m_nSamples - 1] = x;
		m_SettleY[m_nSamples - 1] = y;
		if (m_nSamples < SettleSamples)
		{
			return;
		}
		Settle ();
	}
	else					// a far jump counts only when the next reading is near it too
	{
		int nFar = 4 * m_nSlop;
		int jx = x - m_xa, jy = y - m_ya;
		if (jx > nFar || jx < -nFar || jy > nFar || jy < -nFar)
		{
			int cx = x - m_xc, cy = y - m_yc;
			if (!m_bCandidate || cx > 2 * m_nSlop || cx < -2 * m_nSlop || cy > 2 * m_nSlop || cy < -2 * m_nSlop)
			{
				m_bCandidate = true;
				m_xc = x;
				m_yc = y;
				StepToValue (MAX_STEPS_PER_UPDATE);
				return;
			}
		}
		m_bCandidate = false;
		m_xa = x;
		m_ya = y;
	}
	x = m_xa;
	y = m_ya;

	// The zone where the touch settled keeps it wherever it goes: a button is let go when the finger has left it (by more
	// than the slop); the scroller, the bar and the voice's name follow the finger even off their zone, and nothing
	// else is ever hit on the way.
	bool bOutside;
	if (TapZone (m_Zone.Kind) && m_Zone.Kind != ZoneRow)
	{
		bOutside =    x < m_Zone.x - m_nSlop || x >= m_Zone.x + m_Zone.w + m_nSlop
			   || y < m_Zone.y - m_nSlop || y >= m_Zone.y + m_Zone.h + m_nSlop;
	}
	else			// a row too: a short swipe inside it must not select it
	{
		int dx = x - m_x0, dy = y - m_y0;
		int nSlop = m_Zone.Kind == ZoneRow ? m_nSlop * 3 / 2 : m_nSlop;
		bOutside = dx > nSlop || dx < -nSlop || dy > nSlop || dy < -nSlop;
	}
	m_nOutside = bOutside ? m_nOutside + 1 : 0;
	if (!m_bMoved && m_nOutside >= MoveSamples)
	{
		m_bMoved = true;
		m_nMovedAt = m_nSamples;
		if (m_Zone.Kind == ZoneScroller && !m_bThumb)	// a drag from the track: the thumb's middle follows the finger
		{
			m_bThumb = true;
			m_nThumbGrab = m_Layout.nThumbH / 2;
		}
	}
	int dx = x - m_x0;

	switch (m_Zone.Kind)
	{
	case ZoneCarousel:
		if (m_bMoved)
		{
			int nSteps = -dx / m_nSwipeStep;	// swiped left: the next one
			while (m_nDragDone < nSteps)
			{
				Emit (CSwipeGesture::EventStepUp);
				m_nDragDone++;
			}
			while (m_nDragDone > nSteps)
			{
				Emit (CSwipeGesture::EventStepDown);
				m_nDragDone--;
			}
		}
		break;

	case ZoneScroller:
		if (m_bThumb && m_pScreen != 0 && m_pScreen->nItems > 1)
		{
			int nTravel = m_Layout.nTrackH - m_Layout.nThumbH;
			int nTop = y - m_nThumbGrab - m_Layout.nTrackY;
			nTop = nTop < 0 ? 0 : nTop > nTravel ? nTravel : nTop;
			int nItem = nTravel > 0 ? (nTop * ((int) m_pScreen->nItems - 1) + nTravel / 2) / nTravel : 0;
			StepToItem (nItem, MAX_STEPS_PER_UPDATE);
		}
		break;

	case ZoneSlider:
		if (m_pScreen != 0 && m_Layout.nSliderW > 0)
		{
			int nX = x - m_Layout.nSliderX;
			nX = nX < 0 ? 0 : nX > m_Layout.nSliderW ? m_Layout.nSliderW : nX;
			int nSpan = m_pScreen->nMax - m_pScreen->nMin;
			SetTarget (m_pScreen->nMin + (nX * nSpan + m_Layout.nSliderW / 2) / m_Layout.nSliderW);
		}
		break;

	default:
		if (Repeats (m_Zone.Kind) && !m_bMoved)
		{
			if (!m_bRepeating && nMs - m_nDownMs >= m_nHoldMs)
			{
				m_bRepeating = true;
				m_nNextRepeat = nMs;
			}
			if (m_bRepeating && (int) (nMs - m_nNextRepeat) >= 0)
			{
				m_nRepeats++;
				RepeatStep ();
				m_nNextRepeat = nMs + m_nRepeatMs;
			}
		}
		break;
	}

	StepToValue (MAX_STEPS_PER_UPDATE);
}
