//
// server.h
//
// The stub's web server (ports 80 and 8080). No password: trusted LAN only.
//   GET  /status                       one line
//   GET  /log                          SD:/BOOT.LOG
//   POST /run       kernel image       run it once (the card is not changed; it reverts by itself if it fails)
//   POST /install   kernel image       write it as SD:/minidexed.img; only an image that ran and confirmed itself
//   POST /install-stub  stub image     write it as SD:/kernel8.img; only the stub that is running now, from RAM
//   POST /file?name=N  file            write SD:/N (settings files, not kernels)
//   POST /rollback  confirm=1          swap minidexed.img with minidexed.bak
//   POST /reboot    confirm=1          start MiniDexed from the card
//
#ifndef _stub_server_h
#define _stub_server_h

#include <circle/net/httpdaemon.h>
#include <circle/string.h>

struct TStubState
{
	const char *pReason;		// why the stub is running instead of MiniDexed
	boolean bOnTrial;		// this stub was uploaded and runs from RAM
	boolean bConfirmed;		// ... and has proved itself
	volatile boolean bReboot;	// restart once the reply has gone out
};
extern TStubState g_Stub;
extern const char g_BuildStamp[];

void BootLog (const char *pFormat, ...);
u8 *LoadFile (const char *pName, unsigned *pLength);	// 0 if missing or unreadable; delete [] it

class CStubServer : public CHTTPDaemon
{
public:
	CStubServer (CNetSubSystem *pNetSubSystem, u16 usPort, CSocket *pSocket = 0);

	CHTTPDaemon *CreateWorker (CNetSubSystem *pNetSubSystem, CSocket *pSocket);

	THTTPStatus GetContent (const char *pPath, const char *pParams, const char *pFormData,
				u8 *pBuffer, unsigned *pLength, const char **ppContentType);

private:
	void Upload (const char *pPath, const char *pParams, CString *pReply);

private:
	u16 m_usPort;
};

#endif
