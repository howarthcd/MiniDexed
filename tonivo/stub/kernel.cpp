//
// kernel.cpp
//
#include "kernel.h"
#include "server.h"
#include <circle/chainboot.h>
#include <circle/gpiopin.h>
#include <circle/startup.h>
#include <circle/util.h>
#include <Properties/propertiesfatfsfile.h>

#define TOUCH_IRQ_PIN		17	// low while the screen is touched: held at power-on = stay in the stub
#define SETTLE_SECONDS		10	// an uploaded stub is on the network this long = confirmed
#define NO_NETWORK_SECONDS	90

CKernel::CKernel (void)
:	m_Timer (&m_Interrupt),
	m_Logger (LogNotice, &m_Timer),
	m_EMMC (&m_Interrupt, &m_Timer, &m_ActLED),
	m_pSPI (0),
	m_pScreen (0),
	m_pNet (0)
{
}

boolean CKernel::Initialize (void)
{
	return	   m_Logger.Initialize (&m_NullDevice)
		&& m_Interrupt.Initialize ()
		&& m_Timer.Initialize ()
		&& m_EMMC.Initialize ()
		&& f_mount (&m_FileSystem, "SD:", 1) == FR_OK;
}

// Hands over to a kernel image in memory, guarded by the watchdog.
boolean CKernel::Start (u8 *pImage, unsigned nLength, TBootSource Source)
{
	TBootInfo Info = BootInfoRead ();
	Info.nState = BootArmed;
	Info.nSource = Source;
	Info.nImageCrc = Crc32 (pImage, nLength);
	BootInfoWrite (Info);

	BootLog ("starting %s (%u bytes)", Source == BootFromRam ? "an uploaded kernel" : "minidexed.img", nLength);
	f_mount (0, "SD:", 0);

	m_Watchdog.Start (CBcmWatchdog::MaxTimeoutSeconds);
	EnableChainBoot (pImage, nLength);

	return TRUE;
}

void CKernel::Run (void)
{
	TBootInfo Info = BootInfoRead ();
	m_Watchdog.Stop ();			// a watchdog reset can leave it armed

	CGPIOPin TouchIRQ (TOUCH_IRQ_PIN, GPIOModeInputPullUp);
	CTimer::SimpleMsDelay (5);
	boolean bTouched = TouchIRQ.Read () == LOW;

	const char *pReason = 0;
	unsigned nLength = 0;
	TBootSource StartSource = BootFromCard;

	if (bTouched)
	{
		pReason = "screen touched at power-on";
	}
	else if (Info.nState == BootStay)
	{
		pReason = "asked for";
	}
	else if (Info.nState == BootRetry)
	{
		StartSource = BootFromCardRetry;		// after the reset: start it again, and stay if that fails too
	}
	else if (Info.nState == BootPending)
	{
		u8 *pImage = LoadFile ("SD:/trial.img", &nLength);
		f_unlink ("SD:/trial.img");		// it runs once
		if (pImage != 0 && Crc32 (pImage, nLength) == Info.nImageCrc)
		{
			Start (pImage, nLength, BootFromRam);
			return;
		}
		BootLog ("trial.img is missing or damaged");
	}
	else if (Info.nState == BootArmed && Info.nSource == BootFromRam)
	{
		// This is an uploaded stub, just started. (Or an upload so broken that it never ran: then the stub
		// takes itself for the new one, which only means that it stays here.)
		g_Stub.bOnTrial = TRUE;
		pReason = "stub on trial";
	}
	else if (Info.nState == BootRunning && Info.nSource == BootFromRam)
	{
		BootLog ("the uploaded kernel failed: back to the card");
	}
	else if (Info.nState == BootArmed || Info.nState == BootRunning)
	{
		BootLog ("minidexed.img failed to start");
		if (Info.nSource == BootFromCard)		// the first failure: one more try, from a fresh reset
		{
			BootLog ("trying it once more after a reset");
			Info.nState = BootRetry;
			BootInfoWrite (Info);
			reboot ();
		}
		pReason = "MiniDexed on the card failed to start";
	}

	if (pReason == 0)
	{
		u8 *pImage = LoadFile ("SD:/minidexed.img", &nLength);
		if (pImage != 0)
		{
			Start (pImage, nLength, StartSource);
			return;
		}
		pReason = "no MiniDexed on the card";
	}

	Serve (pReason);
}

static const u8 *IPSetting (CPropertiesFatFsFile &rProperties, const char *pName, const u8 *pDefault)
{
	const u8 *pValue = rProperties.GetIPAddress (pName);
	return pValue != 0 && (pValue[0] | pValue[1] | pValue[2] | pValue[3]) != 0 ? pValue : pDefault;
}

// The network settings are MiniDexed's own (minidexed.ini); the defaults are those of tonivo-rp.
boolean CKernel::StartNetwork (void)
{
	static const u8 Address[] = { 192, 168, 1, 250 };
	static const u8 NetMask[] = { 255, 255, 255, 0 };
	static const u8 Gateway[] = { 192, 168, 1, 1 };

	CPropertiesFatFsFile Properties ("SD:/minidexed.ini", &m_FileSystem);
	Properties.Load ();

	u8 IP[4], Mask[4], Router[4], DNS[4];		// GetIPAddress returns a shared buffer: copy each
	memcpy (IP, IPSetting (Properties, "NetworkIPAddress", Address), 4);
	memcpy (Mask, IPSetting (Properties, "NetworkSubnetMask", NetMask), 4);
	memcpy (Router, IPSetting (Properties, "NetworkDefaultGateway", Gateway), 4);
	memcpy (DNS, IPSetting (Properties, "NetworkDNSServer", Router), 4);

	CBcm4343Device *pWLAN = new CBcm4343Device ("SD:firmware/");
	if (!pWLAN->Initialize ())
	{
		BootLog ("WiFi failed to start (firmware files?)");
		return FALSE;
	}
	m_pNet = new CNetSubSystem (IP, Mask, Router, DNS, "MiniDexed", NetDeviceTypeWLAN);
	if (!m_pNet->Initialize (FALSE))
	{
		return FALSE;
	}
	CWPASupplicant *pSupplicant = new CWPASupplicant ("SD:wpa_supplicant.conf");
	if (!pSupplicant->Initialize ())
	{
		BootLog ("WiFi join failed to start (wpa_supplicant.conf?)");
		return FALSE;
	}
	return TRUE;
}

static void NoGesture (CSwipeGesture::TEvent, void *)
{
}

void CKernel::Show (const char *pReason)
{
	m_pSPI = new CSPIMaster (1000000, 0, 0, 0);
	if (!m_pSPI->Initialize ())
	{
		return;
	}

	CPropertiesFatFsFile Properties ("SD:/minidexed.ini", &m_FileSystem);
	Properties.Load ();
	CTFTTouchDevice::TSettings Settings;
	Settings.nDCPin = 24;
	Settings.nResetPin = 25;
	Settings.nBacklightPin = 22;
	Settings.nTouchIRQPin = 0;				// no touch: a message only
	Settings.nSPIClockHz = 32000000;
	const char *pPanel = Properties.GetString ("TFTPanel", "MSP4021");
	Settings.bILI9341 = strcmp (pPanel, "MSP2807") == 0 || strcmp (pPanel, "ILI9341") == 0;
	Settings.nPanelWidth = Settings.bILI9341 ? 320 : 480;
	Settings.nPanelHeight = Settings.bILI9341 ? 240 : 320;
	Settings.bPortrait = Properties.GetNumber ("TFTPortrait", 0) != 0;
	Settings.bRotate180 = Properties.GetNumber ("TFTRotate180", 0) != 0;
	Settings.bListSwipe = false;
	Settings.nSwipePixels = 40;
	Settings.nRepeatPixels = 80;
	Settings.nLongPressMs = 400;
	Settings.nDoubleTapMs = 400;

	m_pScreen = new CTFTTouchDevice (m_pSPI, Settings, 30, 6, NoGesture, 0);
	if (!m_pScreen->Initialize ())
	{
		return;
	}

	CString Text;
	Text.Format ("\x1B[H\x1B[J\x1B[?25lMiniDexed update stub\n\n%s\n\nhttp://192.168.1.250/", pReason);
	m_pScreen->Write ((const char *) Text, Text.GetLength ());
	m_pScreen->Flush ();
}

void CKernel::Serve (const char *pReason)
{
	g_Stub.pReason = pReason;
	BootLog ("stub: %s", pReason);

	TBootInfo Info = BootInfoRead ();
	if (g_Stub.bOnTrial)
	{
		m_Watchdog.Start (CBcmWatchdog::MaxTimeoutSeconds);
		Info.nState = BootRunning;
		BootInfoWrite (Info);
	}

	Show (pReason);

	boolean bNetwork = StartNetwork ();
	boolean bServing = FALSE;
	unsigned nSince = 0, nRebootAt = 0;

	while (42 == 42)
	{
		m_Scheduler.MsSleep (50);
		unsigned nNow = m_Timer.GetUptime ();
		boolean bUp = bNetwork && m_pNet->IsRunning ();

		if (bUp && !bServing)
		{
			new CStubServer (m_pNet, 80);
			new CStubServer (m_pNet, 8080);
			bServing = TRUE;
			nSince = nNow;
		}

		if (g_Stub.bOnTrial && !g_Stub.bConfirmed)
		{
			if (bUp && nNow - nSince >= SETTLE_SECONDS)
			{
				m_Watchdog.Stop ();
				g_Stub.bConfirmed = TRUE;
				Info = BootInfoRead ();
				Info.nState = BootConfirmed;
				BootInfoWrite (Info);
				BootLog ("the uploaded stub confirmed itself");
			}
			else if (bServing || nNow < NO_NETWORK_SECONDS)
			{
				m_Watchdog.Start (CBcmWatchdog::MaxTimeoutSeconds);
			}
		}

		if (g_Stub.bReboot)
		{
			if (nRebootAt == 0)
			{
				nRebootAt = nNow + 2;
			}
			else if (nNow >= nRebootAt)
			{
				f_mount (0, "SD:", 0);
				reboot ();
			}
		}
	}
}
