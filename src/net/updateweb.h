//
// updateweb.h
//
// MiniDexed's own web server (ports 80 and 8080): status, reboot, and "reboot into the stub", which does the
// uploading (this kernel is multi-core and cannot hand over to another one itself). No password: trusted LAN only.
//   GET  /status                 one line
//   POST /stub    confirm=1      restart into the stub
//   POST /reboot  confirm=1      restart MiniDexed from the card
//   GET  /                       the configuration page (tone generators, voices, performances, touch, screen)
//   GET  /screen?row=N&half=H    8 lines of the panel's picture, RGB565 (tonivo/screenshot.py, and the page)
//   GET  /api/state | banks | voices?bank=N | perfs | perf?id=N | save | set?tg=N&p=ch|vol|pan|bank|prog&v=V | ini?swipe=..
//
#ifndef _net_updateweb_h
#define _net_updateweb_h

#include <circle/net/httpdaemon.h>

class CMiniDexed;

class CUpdateWeb : public CHTTPDaemon
{
public:
	CUpdateWeb (CNetSubSystem *pNetSubSystem, u16 usPort, CSocket *pSocket = 0);

	CHTTPDaemon *CreateWorker (CNetSubSystem *pNetSubSystem, CSocket *pSocket);

	THTTPStatus GetContent (const char *pPath, const char *pParams, const char *pFormData,
				u8 *pBuffer, unsigned *pLength, const char **ppContentType);

	static void SetSynth (CMiniDexed *pSynth);	// before the first request: what the page configures

private:
	u16 m_usPort;
};

#endif
