//
// updateweb.cpp
//
#include "updateweb.h"
#include "../bootguard.h"
#include "../tfttouchdevice.h"
#include <stdlib.h>
#include <circle/string.h>
#include <circle/util.h>

CUpdateWeb::CUpdateWeb (CNetSubSystem *pNetSubSystem, u16 usPort, CSocket *pSocket)
:	CHTTPDaemon (pNetSubSystem, pSocket, 8192, usPort, 0, 10),
	m_usPort (usPort)
{
}

CHTTPDaemon *CUpdateWeb::CreateWorker (CNetSubSystem *pNetSubSystem, CSocket *pSocket)
{
	return new CUpdateWeb (pNetSubSystem, m_usPort, pSocket);
}

THTTPStatus CUpdateWeb::GetContent (const char *pPath, const char *pParams, const char *pFormData,
				    u8 *pBuffer, unsigned *pLength, const char **ppContentType)
{
	CBootGuard *pGuard = CBootGuard::Get ();
	CString Reply;

	boolean bStub = strcmp (pPath, "/stub") == 0;
	if (strcmp (pPath, "/") == 0 || strcmp (pPath, "/status") == 0)
	{
		pGuard->GetStatus (&Reply);
		Reply.Append ("\n");
	}
	else if (bStub || strcmp (pPath, "/reboot") == 0)
	{
		if (strstr (pFormData, "confirm=1") == 0)
		{
			Reply = "NOT REBOOTED: send confirm=1 by POST\n";
		}
		else
		{
			pGuard->RequestReboot (bStub);
			Reply = bStub ? "REBOOTING into the stub\n" : "REBOOTING\n";
		}
	}
	else if (strcmp (pPath, "/screen") == 0)
	{
		// /screen?row=N&half=H: lines 8 * (2N + H) to +7 of the picture last sent, RGB565 high byte first (tools/screenshot.py)
		const char *pRow = strstr (pParams, "row=");
		const char *pHalf = strstr (pParams, "half=");
		unsigned nFirst = (pRow ? (unsigned) strtoul (pRow + 4, 0, 10) * 16 : 0) + (pHalf && pHalf[5] == '1' ? 8 : 0);
		unsigned nBytes = CTFTTouchDevice::Width * 8 * 2;
		if (pRow != 0 && nBytes <= *pLength && CTFTTouchDevice::GetLines (nFirst, 8, pBuffer))
		{
			*pLength = nBytes;
			*ppContentType = "application/octet-stream";
			return HTTPOK;
		}
		Reply = "no such row, or no display\n";
	}
	else
	{
		return HTTPNotFound;
	}

	unsigned nLength = Reply.GetLength ();
	if (nLength > *pLength)
	{
		return HTTPInternalServerError;
	}
	memcpy (pBuffer, (const char *) Reply, nLength);
	*pLength = nLength;
	*ppContentType = "text/plain";

	return HTTPOK;
}
