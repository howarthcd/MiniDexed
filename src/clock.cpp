//
// clock.cpp
//
// Ported from tonivo-rp (src/clock.cpp, same owner): the NTP task, the zone table with its daylight saving rules and
// the date arithmetic are unchanged. Changes: BootLog -> the system log, the NTP server and the zone come from
// minidexed.ini (NTPServer, ClockTimeZone), TZ.TXT is only read (the web page cannot set the zone), no ClockSetZone().
//
#include "clock.h"
#include <circle/logger.h>
#include <string>
#include <circle/net/dnsclient.h>
#include <circle/net/ntpclient.h>
#include <circle/net/ipaddress.h>
#include <circle/sched/scheduler.h>
#include <circle/timer.h>
#include <fatfs/ff.h>

LOGMODULE ("clock");

static std::string s_Server = "pool.ntp.org";
#define NTP_SERVER	s_Server.c_str ()
#define NTP_ATTEMPTS	4		// each one: a DNS lookup and up to 3 NTP requests (1 s apart); 5 s between attempts
#define RESYNC_S	(24 * 3600)	// once set, the time is fetched again daily (the crystal drifts a few seconds a day) ...
#define RESYNC_RETRY_S	3600		// ... when WiFi is up; if there is no answer, again an hour later
#define WIFI_CHECK_S	10		// how often the WiFi state is looked at: a reconnect fetches the time at once

enum { RuleNone, RuleEU, RuleUS, RuleAU };

struct TZone
{
	const char *Name;
	const char *Std, *Dst;		// abbreviations
	int StdMin;			// standard time minus UTC, minutes
	unsigned Rule;			// daylight saving: +1 hour while in force
};

static const TZone s_Zones[] =
{
	{ "UK (GMT/BST)",			"GMT",  "BST",  0,    RuleEU },	// the default
	{ "UTC",				"UTC",  "UTC",  0,    RuleNone },
	{ "Ireland (GMT/IST)",			"GMT",  "IST",  0,    RuleEU },
	{ "Central Europe (CET/CEST)",		"CET",  "CEST", 60,   RuleEU },
	{ "Eastern Europe (EET/EEST)",		"EET",  "EEST", 120,  RuleEU },
	{ "US Eastern (EST/EDT)",		"EST",  "EDT",  -300, RuleUS },
	{ "US Central (CST/CDT)",		"CST",  "CDT",  -360, RuleUS },
	{ "US Mountain (MST/MDT)",		"MST",  "MDT",  -420, RuleUS },
	{ "US Pacific (PST/PDT)",		"PST",  "PDT",  -480, RuleUS },
	{ "India (IST)",			"IST",  "IST",  330,  RuleNone },
	{ "Japan (JST)",			"JST",  "JST",  540,  RuleNone },
	{ "Australia East (AEST/AEDT)",		"AEST", "AEDT", 600,  RuleAU },
};
#define ZONES	(sizeof s_Zones / sizeof s_Zones[0])

static volatile boolean s_bValid = FALSE;
static unsigned s_nZone = 0;

// Days since 1 Jan 1970 of a date, and the reverse (H. Hinnant's algorithms).
static int DaysFromCivil (int y, unsigned m, unsigned d)
{
	y -= m <= 2;
	int era = (y >= 0 ? y : y - 399) / 400;
	unsigned yoe = (unsigned) (y - era * 400);
	unsigned doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
	unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + (int) doe - 719468;
}

static int YearOf (int nDays)
{
	nDays += 719468;
	int era = (nDays >= 0 ? nDays : nDays - 146096) / 146097;
	unsigned doe = (unsigned) (nDays - era * 146097);
	unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	unsigned mp = (5 * doy + 2) / 153;
	return (int) yoe + era * 400 + (mp >= 10);
}

static unsigned Weekday (int nDays)		// 0 = Sunday (1 Jan 1970 was a Thursday)
{
	return (unsigned) ((nDays % 7 + 11) % 7);
}

static int NthSunday (int y, unsigned m, unsigned n)	// n = 1, 2, ...
{
	int d1 = DaysFromCivil (y, m, 1);
	return d1 + (int) ((7 - Weekday (d1)) % 7) + 7 * (int) (n - 1);
}

static int LastSunday (int y, unsigned m)
{
	int dLast = DaysFromCivil (m == 12 ? y + 1 : y, m == 12 ? 1 : m + 1, 1) - 1;
	return dLast - (int) Weekday (dLast);
}

static boolean InDst (const TZone &Z, s64 t)	// t = seconds since 1970, UTC
{
	int y = YearOf ((int) (t / 86400));
	s64 nStd = Z.StdMin * 60;
	s64 a, b;
	switch (Z.Rule)
	{
	case RuleEU:	// last Sunday of March to last Sunday of October, 01:00 UTC
		a = (s64) LastSunday (y, 3) * 86400 + 3600;
		b = (s64) LastSunday (y, 10) * 86400 + 3600;
		return t >= a && t < b;

	case RuleUS:	// second Sunday of March 02:00 local to first Sunday of November 02:00 local (daylight time)
		a = (s64) NthSunday (y, 3, 2) * 86400 + 7200 - nStd;
		b = (s64) NthSunday (y, 11, 1) * 86400 + 7200 - (nStd + 3600);
		return t >= a && t < b;

	case RuleAU:	// first Sunday of October 02:00 local to first Sunday of April 03:00 local (southern summer)
		a = (s64) NthSunday (y, 10, 1) * 86400 + 7200 - nStd;
		b = (s64) NthSunday (y, 4, 1) * 86400 + 10800 - (nStd + 3600);
		return t >= a || t < b;

	default:
		return FALSE;
	}
}

CClockTask::CClockTask (CNetSubSystem *pNet, const char *pServer)
:	m_pNet (pNet)
{
	if (pServer != 0 && *pServer != '\0')
	{
		s_Server = pServer;
	}
	SetName ("clock");
}

// One DNS lookup and NTP query; sets Circle's timer (UTC) on an answer.
boolean CClockTask::Fetch (void)
{
	CIPAddress Server;
	CDNSClient DNS (m_pNet);
	if (!DNS.Resolve (NTP_SERVER, &Server))
	{
		return FALSE;
	}
	CNTPClient NTP (m_pNet);
	unsigned nTime = NTP.GetTime (Server);
	return nTime != 0 && CTimer::Get ()->SetTime (nTime, FALSE);
}

void CClockTask::Run (void)
{
	unsigned nTry;
	for (nTry = 1; nTry <= NTP_ATTEMPTS && !Fetch (); nTry++)
	{
		CScheduler::Get ()->Sleep (5);
	}
	if (nTry > NTP_ATTEMPTS)
	{
		LOGWARN ("No answer from %s, no clock shown", NTP_SERVER);
		return;				// the task ends; the screen shows no clock until the next boot
	}
	s_bValid = TRUE;
	unsigned h, m;
	const char *pZone;
	ClockLocal (&h, &m, &pZone);
	LOGNOTE ("Set from %s (try %u), %02u:%02u %s", NTP_SERVER, nTry, h, m, pZone);

	// Re-sync once a day and straight after WiFi comes back, never while it is down; the clock keeps running meanwhile.
	unsigned nDue = RESYNC_S;		// seconds until the next fetch
	boolean bWasUp = TRUE;
	while (1)
	{
		CScheduler::Get ()->Sleep (WIFI_CHECK_S);
		nDue = nDue > WIFI_CHECK_S ? nDue - WIFI_CHECK_S : 0;
		boolean bUp = m_pNet->IsRunning ();
		if (bUp && (!bWasUp || nDue == 0))
		{
			boolean bOK = Fetch ();
			nDue = bOK ? RESYNC_S : RESYNC_RETRY_S;
			if (!bWasUp)
			{
				LOGNOTE ("Network back, time %s", bOK ? "fetched again" : "not fetched (no answer)");
			}
		}
		bWasUp = bUp;
	}
}

boolean ClockValid (void)
{
	return s_bValid;
}

boolean ClockLocal (unsigned *pHour, unsigned *pMinute, const char **ppZone)
{
	if (!s_bValid)
	{
		return FALSE;
	}
	const TZone &Z = s_Zones[s_nZone];
	s64 t = (s64) CTimer::Get ()->GetUniversalTime ();
	boolean bDst = InDst (Z, t);
	t += (s64) (Z.StdMin + (bDst ? 60 : 0)) * 60;
	unsigned nDay = (unsigned) (t % 86400);
	*pHour = nDay / 3600;
	*pMinute = nDay / 60 % 60;
	if (ppZone != 0)
	{
		*ppZone = bDst ? Z.Dst : Z.Std;
	}
	return TRUE;
}

unsigned ClockZone (void)
{
	return s_nZone;
}

unsigned ClockZones (void)
{
	return ZONES;
}

const char *ClockZoneName (unsigned nZone)
{
	return nZone < ZONES ? s_Zones[nZone].Name : "?";
}

void ClockSetZoneIndex (unsigned nZone)
{
	if (nZone < ZONES)
	{
		s_nZone = nZone;
	}
}

void ClockLoadZone (void)
{
	FIL File;
	if (f_open (&File, "SD:/TZ.TXT", FA_READ) != FR_OK)
	{
		return;
	}
	char Text[4] = { 0 };
	UINT nRead = 0;
	f_read (&File, Text, 3, &nRead);
	f_close (&File);
	unsigned n = 0, i = 0;
	while (i < nRead && Text[i] >= '0' && Text[i] <= '9')
	{
		n = n * 10 + (unsigned) (Text[i++] - '0');
	}
	if (i > 0 && n < ZONES)
	{
		s_nZone = n;
	}
}
