//
// bootguard.cpp
//
#include "bootguard.h"
#include <circle/timer.h>
#include <circle/startup.h>
#include <assert.h>

#define INIT_LIMIT_SECONDS	120	// the longest start-up before the watchdog is left to reset
#define SETTLE_SECONDS		10
#define NO_NETWORK_SECONDS	90	// an uploaded kernel without a network is rejected after this

#define BUILD_STAMP		"MiniDexed-Tonivo app " __DATE__ " " __TIME__	// tonivo/deploy.sh looks for it

static const char BuildStamp[] = BUILD_STAMP;

CBootGuard *CBootGuard::s_pThis = 0;

CBootGuard::CBootGuard (void)
:	m_bGuarded (FALSE),
	m_bConfirmed (FALSE),
	m_bGiveUp (FALSE),
	m_bLoopRunning (FALSE),
	m_nTimerTicks (0),
	m_nLoopSince (0),
	m_nNetworkSince (0),
	m_nReboot (0),
	m_nRebootAt (0)
{
	assert (s_pThis == 0);
	s_pThis = this;

	m_Info = BootInfoRead ();
	if (m_Info.nState == BootArmed)
	{
		m_bGuarded = TRUE;
		m_Watchdog.Start (CBcmWatchdog::MaxTimeoutSeconds);
		m_Info.nState = BootRunning;
		BootInfoWrite (m_Info);
	}
}

CBootGuard *CBootGuard::Get (void)
{
	return s_pThis;
}

void CBootGuard::StartFeeding (void)
{
	if (m_bGuarded)
	{
		CTimer::Get ()->RegisterPeriodicHandler (TimerHandler);
	}
}

void CBootGuard::TimerHandler (void)
{
	CBootGuard *p = s_pThis;
	if (p != 0 && !p->m_bLoopRunning && ++p->m_nTimerTicks < INIT_LIMIT_SECONDS * HZ)
	{
		p->m_Watchdog.Start (CBcmWatchdog::MaxTimeoutSeconds);
	}
}

void CBootGuard::Poll (boolean bNetworkUp)
{
	unsigned nNow = CTimer::Get ()->GetUptime ();

	if (m_nReboot != 0)
	{
		if (m_nRebootAt == 0)
		{
			m_nRebootAt = nNow + 2;			// let the reply go out
		}
		else if (nNow >= m_nRebootAt)
		{
			m_Info.nState = m_nReboot == 2 ? BootStay : BootNone;
			BootInfoWrite (m_Info);
			reboot ();
		}
	}

	if (!m_bGuarded || m_bConfirmed || m_bGiveUp)
	{
		return;
	}

	if (!m_bLoopRunning)
	{
		m_bLoopRunning = TRUE;				// from now on only the main loop feeds
		m_nLoopSince = nNow;
	}
	m_Watchdog.Start (CBcmWatchdog::MaxTimeoutSeconds);

	if (m_Info.nSource != BootFromRam)
	{
		if (nNow - m_nLoopSince >= SETTLE_SECONDS)
		{
			Confirm ();
		}
		return;
	}

	if (!bNetworkUp)
	{
		m_nNetworkSince = 0;
		if (nNow - m_nLoopSince >= NO_NETWORK_SECONDS)
		{
			m_bGiveUp = TRUE;			// no more feeding: the watchdog resets into the stub
		}
	}
	else if (m_nNetworkSince == 0)
	{
		m_nNetworkSince = nNow;
	}
	else if (nNow - m_nNetworkSince >= SETTLE_SECONDS)
	{
		Confirm ();
	}
}

void CBootGuard::Confirm (void)
{
	m_Watchdog.Stop ();
	m_bConfirmed = TRUE;
	m_Info.nState = BootConfirmed;
	if (m_Info.nSource == BootFromRam)
	{
		m_Info.nConfirmedCrc = m_Info.nImageCrc;		// the stub will install only this image
	}
	BootInfoWrite (m_Info);
}

void CBootGuard::RequestReboot (boolean bToStub)
{
	m_nReboot = bToStub ? 2 : 1;
}

void CBootGuard::GetStatus (CString *pStatus) const
{
	assert (pStatus != 0);
	pStatus->Format ("app build %s | source %s | trial %s | up %us",
			 BuildStamp + sizeof "MiniDexed-Tonivo app " - 1,
			 !m_bGuarded ? "direct" : m_Info.nSource == BootFromRam ? "ram" : "card",
			 !m_bGuarded ? "no" : m_bConfirmed ? "confirmed" : "pending",
			 CTimer::Get ()->GetUptime ());
}
