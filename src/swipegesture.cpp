//
// swipegesture.cpp
//
#include "swipegesture.h"

CSwipeGesture::CSwipeGesture (unsigned nSwipePixels, unsigned nRepeatPixels, unsigned nLongPressMs,
			      unsigned nDoubleTapMs, THandler *pHandler, void *pParam, bool bSwipeOnly, unsigned nTapSlopPixels)
:	m_nSwipePixels (nSwipePixels ? nSwipePixels : 1),
	m_nRepeatPixels (nRepeatPixels),
	m_nLongPressMs (nLongPressMs),
	m_nDoubleTapMs (nDoubleTapMs),
	m_pHandler (pHandler),
	m_pParam (pParam),
	m_bSwipeOnly (bSwipeOnly),
	m_nTapSlop ((int) nTapSlopPixels),
	m_nMaxMoved (0),
	m_bDown (false),
	m_bHeld (false),
	m_nSteps (0),
	m_nAnchorX (0),
	m_nDownAt (0),
	m_bSecondTap (false),
	m_bTapPending (false),
	m_nTapAt (0)
{
}

void CSwipeGesture::Emit (TEvent Event)
{
	(*m_pHandler) (Event, m_pParam);
}

// The waiting tap turned out to be a single one.
void CSwipeGesture::FlushTap (void)
{
	if (m_bTapPending)
	{
		m_bTapPending = false;
		Emit (EventSelect);
	}
}

CSwipeGesture::TState CSwipeGesture::GetState (void) const
{
	return !m_bDown ? StateIdle : m_bHeld ? StateHeld : StateTouched;
}

void CSwipeGesture::Update (bool bDown, int nX, unsigned nNowMs)
{
	if (bDown && !m_bDown)
	{
		m_bDown = true;
		m_bHeld = false;
		m_nSteps = 0;
		m_nAnchorX = nX;
		m_nMaxMoved = 0;
		m_nDownAt = nNowMs;
		m_bSecondTap = m_bTapPending && nNowMs - m_nTapAt <= m_nDoubleTapMs;
		if (!m_bSecondTap)
		{
			FlushTap ();
		}
		return;
	}

	if (bDown)
	{
		int nMoved = nX - m_nAnchorX;
		int nDistance = nMoved < 0 ? -nMoved : nMoved;
		if (nDistance > m_nMaxMoved)
		{
			m_nMaxMoved = nDistance;
		}

		if (!m_bHeld && m_nSteps == 0 && nDistance < m_nSwipePixels
		    && (m_nTapSlop == 0 || m_nMaxMoved < m_nTapSlop) && nNowMs - m_nDownAt >= m_nLongPressMs)
		{
			FlushTap ();
			m_bSecondTap = false;
			m_bHeld = true;
		}

		for (;;)
		{
			int nNeeded = m_nSteps == 0 ? m_nSwipePixels : m_nRepeatPixels;
			nMoved = nX - m_nAnchorX;
			if (nNeeded == 0 || (nMoved < nNeeded && nMoved > -nNeeded))
			{
				break;
			}

			FlushTap ();
			m_bSecondTap = false;
			m_nAnchorX += nMoved > 0 ? nNeeded : -nNeeded;
			m_nSteps++;
			if (m_bHeld)
			{
				Emit (nMoved > 0 ? EventPressAndStepUp : EventPressAndStepDown);
			}
			else
			{
				Emit (nMoved > 0 ? EventStepUp : EventStepDown);
			}
		}
		return;
	}

	if (m_bDown)			// the finger lifted
	{
		m_bDown = false;
		if (m_nSteps != 0 || m_bSwipeOnly || (m_nTapSlop != 0 && m_nMaxMoved >= m_nTapSlop))
		{
			return;
		}
		if (m_bHeld)
		{
			Emit (EventBack);
		}
		else if (m_bSecondTap)
		{
			m_bTapPending = false;
			Emit (EventHome);
		}
		else
		{
			m_bTapPending = true;
			m_nTapAt = nNowMs;
		}
		return;
	}

	if (m_bTapPending && nNowMs - m_nTapAt > m_nDoubleTapMs)
	{
		FlushTap ();
	}
}
