//
// updateweb.h
//
// MiniDexed's own web server (ports 80 and 8080): status, reboot, and "reboot into the stub", which does the
// uploading (this kernel is multi-core and cannot hand over to another one itself). No password: trusted LAN only.
//   GET  /status                 one line
//   POST /stub    confirm=1      restart into the stub
//   POST /reboot  confirm=1      restart MiniDexed from the card
//
#ifndef _net_updateweb_h
#define _net_updateweb_h

#include <circle/net/httpdaemon.h>

class CUpdateWeb : public CHTTPDaemon
{
public:
	CUpdateWeb (CNetSubSystem *pNetSubSystem, u16 usPort, CSocket *pSocket = 0);

	CHTTPDaemon *CreateWorker (CNetSubSystem *pNetSubSystem, CSocket *pSocket);

	THTTPStatus GetContent (const char *pPath, const char *pParams, const char *pFormData,
				u8 *pBuffer, unsigned *pLength, const char **ppContentType);

private:
	u16 m_usPort;
};

#endif
