//
// bootguard.h
//
// MiniDexed's side of the update scheme. When the stub has chain-booted this kernel, the hardware watchdog is
// running: it is fed until this kernel has proved itself, so that a kernel that crashes or hangs is replaced by the
// stub. A kernel from the card has proved itself once the main loop has run for 10 s; an uploaded kernel on trial
// must also be on the network (or it could not be updated again). Without a stub nothing here does anything.
//
#ifndef _bootguard_h
#define _bootguard_h

#include <circle/bcmwatchdog.h>
#include <circle/string.h>
#include <circle/types.h>
#include "bootinfo.h"

class CBootGuard
{
public:
	CBootGuard (void);		// construct early: it tells the stub that this kernel has started

	void StartFeeding (void);	// once the timer runs: feeds the watchdog while the kernel initializes
	void Poll (boolean bNetworkUp);	// from the main loop

	void RequestReboot (boolean bToStub);	// from the web server; carried out by Poll() a second later
	void GetStatus (CString *pStatus) const;

	static CBootGuard *Get (void);

private:
	void Confirm (void);
	static void TimerHandler (void);

private:
	CBcmWatchdog m_Watchdog;
	TBootInfo m_Info;
	boolean m_bGuarded;
	boolean m_bConfirmed;
	boolean m_bGiveUp;
	volatile boolean m_bLoopRunning;
	unsigned m_nTimerTicks;
	unsigned m_nLoopSince;
	unsigned m_nNetworkSince;
	volatile int m_nReboot;		// 0 no, 1 normal, 2 into the stub
	unsigned m_nRebootAt;

	static CBootGuard *s_pThis;
};

#endif
