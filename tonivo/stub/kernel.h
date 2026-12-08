//
// kernel.h
//
// The stub: starts MiniDexed (SD:/minidexed.img), and stays to take updates over WiFi when there is none to start,
// when it failed, when it asked for the stub, or when the screen is touched at power-on. See ../README.md.
//
#ifndef _stub_kernel_h
#define _stub_kernel_h

#include <circle/actled.h>
#include <circle/koptions.h>
#include <circle/devicenameservice.h>
#include <circle/nulldevice.h>
#include <circle/exceptionhandler.h>
#include <circle/interrupt.h>
#include <circle/timer.h>
#include <circle/logger.h>
#include <circle/sched/scheduler.h>
#include <circle/bcmwatchdog.h>
#include <circle/spimaster.h>
#include <circle/net/netsubsystem.h>
#include <circle/string.h>
#include <SDCard/emmc.h>
#include <fatfs/ff.h>
#include <wlan/bcm4343.h>
#include <wlan/hostap/wpa_supplicant/wpasupplicant.h>
#include "bootinfo.h"
#include "tfttouchdevice.h"

class CKernel
{
public:
	CKernel (void);

	boolean Initialize (void);

	void Run (void);

private:
	boolean Start (u8 *pImage, unsigned nLength, TBootSource Source);	// chain boot
	void Serve (const char *pReason);	// WiFi and the update server; returns only by rebooting
	boolean StartNetwork (void);
	void Show (const char *pReason);

private:
	// do not change this order
	CActLED			m_ActLED;
	CKernelOptions		m_Options;
	CDeviceNameService	m_DeviceNameService;
	CNullDevice		m_NullDevice;		// the serial pins carry MIDI: no log there
	CExceptionHandler	m_ExceptionHandler;
	CInterruptSystem	m_Interrupt;
	CTimer			m_Timer;
	CLogger			m_Logger;
	CScheduler		m_Scheduler;
	CEMMCDevice		m_EMMC;
	FATFS			m_FileSystem;
	CBcmWatchdog		m_Watchdog;

	CSPIMaster		*m_pSPI;
	CTFTTouchDevice		*m_pScreen;
	CNetSubSystem		*m_pNet;
};

#endif
