//
// bootinfo.h
//
// A few words of RAM that survive a reboot, a watchdog reset and a chain boot (below the kernel, as tonivo-rp does
// it). The stub (tonivo/stub) and MiniDexed use them to tell each other how a start went. See tonivo/README.md.
//
#ifndef _bootinfo_h
#define _bootinfo_h

#include <circle/types.h>

enum TBootState
{
	BootNone	= 0,
	BootPending	= 0x50454E44,	// SD:/trial.img waits to be run once
	BootArmed	= 0x41524D44,	// a kernel has just been chain-booted and is guarded by the watchdog
	BootRunning	= 0x52554E4E,	// ... it has started; still set at the next stub start = it failed
	BootConfirmed	= 0x434F4E46,	// ... it proved itself
	BootStay	= 0x53544159,	// MiniDexed asked for the stub
	BootRetry	= 0x52455452	// the stub's own: the card's MiniDexed failed to start once, one more try after a reset
};

enum TBootSource
{
	BootFromCard	= 1,		// SD:/minidexed.img
	BootFromCardRetry = 3,		// ... the second try after a failed start (the app treats it as the card)
	BootFromRam	= 2		// an uploaded image on trial
};

struct TBootInfo
{
	u32 nState;
	u32 nSource;
	u32 nImageCrc;			// of the kernel that was chain-booted
	u32 nConfirmedCrc;		// of the last uploaded kernel that confirmed itself (0 = none)
	u32 nCheck;
};

TBootInfo BootInfoRead (void);		// all zero if the RAM does not hold a valid record
void BootInfoWrite (TBootInfo Info);
u32 Crc32 (const void *pData, unsigned nLength);

#endif
