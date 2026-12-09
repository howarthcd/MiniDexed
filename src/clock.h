#ifndef _clock_h
#define _clock_h

// Wall clock (ported from tonivo-rp's src/clock.h; see clock.cpp for the changes). When WiFi joins, a small task asks an NTP server (pool.ntp.org) for the time; Circle's timer then keeps it
// (as UTC); the task fetches it again once a day and right after WiFi reconnects, never while it is down. No answer at start-up
// means no clock: ClockValid() stays FALSE and the screen shows none. The Pi 3 has no real-time clock,
// so the time is lost at every power-off. Local time comes from a table of zones with their daylight-saving rules; the zone
// is ClockTimeZone in minidexed.ini (the index in the table in clock.cpp, default 0 = UK: GMT/BST); a TZ.TXT on the card
// (tonivo-rp's file: the index as a number) takes its place. NTPServer in minidexed.ini (empty: no clock).

#include <circle/sched/task.h>
#include <circle/net/netsubsystem.h>
#include <circle/types.h>

class CClockTask : public CTask
{
public:
	CClockTask (CNetSubSystem *pNet, const char *pServer);	// pServer: 0 = pool.ntp.org
	void Run (void);

private:
	boolean Fetch (void);
	CNetSubSystem *m_pNet;
};

boolean ClockValid (void);			// the time came from NTP
boolean ClockLocal (unsigned *pHour, unsigned *pMinute, const char **ppZone = 0);	// FALSE when not valid
unsigned ClockZone (void);
unsigned ClockZones (void);
const char *ClockZoneName (unsigned nZone);	// "UK (GMT/BST)"
void ClockSetZoneIndex (unsigned nZone);	// from the settings (does not write TZ.TXT)
void ClockLoadZone (void);			// reads TZ.TXT (start-up)

#endif
