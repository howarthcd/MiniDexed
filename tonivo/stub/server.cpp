//
// server.cpp
//
#include "server.h"
#include "bootinfo.h"
#include <circle/memorymap.h>
#include <circle/sysconfig.h>
#include <circle/timer.h>
#include <circle/util.h>
#include <fatfs/ff.h>
#include <stdarg.h>

#define MIN_IMAGE_SIZE	0x10000
#define MAX_UPLOAD	(KERNEL_MAX_SIZE + 2000)
#define STAMP_PREFIX	"MiniDexed-Tonivo stub "

TStubState g_Stub = { "starting", FALSE, FALSE, FALSE };
const char g_BuildStamp[] = STAMP_PREFIX __DATE__ " " __TIME__;		// ../deploy.sh looks for it

void BootLog (const char *pFormat, ...)
{
	va_list Args;
	va_start (Args, pFormat);
	CString Line;
	Line.FormatV (pFormat, Args);
	va_end (Args);
	Line.Append ("\n");

	FIL File;
	if (f_open (&File, "SD:/BOOT.LOG", FA_WRITE | FA_OPEN_ALWAYS) != FR_OK)
	{
		return;
	}
	if (f_size (&File) > 8192)
	{
		f_truncate (&File);			// at position 0: start again
	}
	f_lseek (&File, f_size (&File));
	UINT nWritten;
	f_write (&File, (const char *) Line, Line.GetLength (), &nWritten);
	f_close (&File);
}

u8 *LoadFile (const char *pName, unsigned *pLength)
{
	FIL File;
	if (f_open (&File, pName, FA_READ) != FR_OK)
	{
		return 0;
	}
	unsigned nLength = (unsigned) f_size (&File);
	u8 *pData = nLength > 0 && nLength <= KERNEL_MAX_SIZE ? new u8[nLength] : 0;
	UINT nRead = 0;
	if (pData != 0 && (f_read (&File, pData, nLength, &nRead) != FR_OK || nRead != nLength))
	{
		delete [] pData;
		pData = 0;
	}
	f_close (&File);
	*pLength = nLength;
	return pData;
}

// Writes a file and reads it back.
static boolean SaveFile (const char *pName, const u8 *pData, unsigned nLength)
{
	FIL File;
	UINT nDone = 0;
	if (f_open (&File, pName, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
	{
		return FALSE;
	}
	boolean bOK = f_write (&File, pData, nLength, &nDone) == FR_OK && nDone == nLength;
	bOK = f_close (&File) == FR_OK && bOK;
	if (bOK)
	{
		unsigned nRead = 0;
		u8 *pCheck = LoadFile (pName, &nRead);
		bOK = pCheck != 0 && nRead == nLength && memcmp (pCheck, pData, nLength) == 0;
		delete [] pCheck;
	}
	if (!bOK)
	{
		f_unlink (pName);
	}
	return bOK;
}

// Replaces pName with new contents, keeping the old file as pBackup.
static boolean Replace (const char *pName, const char *pBackup, const u8 *pData, unsigned nLength)
{
	if (!SaveFile ("SD:/upload.new", pData, nLength))
	{
		return FALSE;
	}
	f_unlink (pBackup);
	boolean bHadOld = f_rename (pName, pBackup) == FR_OK;
	if (f_rename ("SD:/upload.new", pName) != FR_OK)
	{
		if (bHadOld)
		{
			f_rename (pBackup, pName);
		}
		return FALSE;
	}
	return TRUE;
}

static boolean Contains (const u8 *pData, unsigned nLength, const char *pText)
{
	unsigned nText = strlen (pText);
	for (unsigned i = 0; i + nText <= nLength; i++)
	{
		if (pData[i] == (u8) pText[0] && memcmp (pData + i, pText, nText) == 0)
		{
			return TRUE;
		}
	}
	return FALSE;
}

// A plain file name from "name=...": letters, digits and . _ -, and not a kernel.
static boolean FileName (const char *pParams, char *pName, unsigned nSize)
{
	if (strncmp (pParams, "name=", 5) != 0)
	{
		return FALSE;
	}
	unsigned n = 0;
	for (const char *p = pParams + 5; *p != '\0'; p++, n++)
	{
		boolean bOK =    (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9')
			      || *p == '.' || *p == '_' || *p == '-';
		if (!bOK || n + 1 >= nSize)
		{
			return FALSE;
		}
		pName[n] = *p;
	}
	pName[n] = '\0';
	return n > 0 && pName[0] != '.' && !(n > 4 && strcasecmp (pName + n - 4, ".img") == 0);
}

// Removes the other bank files in sysex/voice that start with the same six digits as pKeep.
static void RemoveSameNumber (const char *pKeep)
{
	for (unsigned i = 0; i < 6; i++)
	{
		if (pKeep[i] < '0' || pKeep[i] > '9')
		{
			return;
		}
	}
	DIR Dir;
	FILINFO Info;
	if (f_opendir (&Dir, "SD:/sysex/voice") != FR_OK)
	{
		return;
	}
	char Doomed[8][64];
	unsigned nDoomed = 0;
	while (f_readdir (&Dir, &Info) == FR_OK && Info.fname[0] != '\0')
	{
		if (strncmp (Info.fname, pKeep, 6) == 0 && strcmp (Info.fname, pKeep) != 0 && nDoomed < 8 && strlen (Info.fname) < 64)
		{
			strcpy (Doomed[nDoomed++], Info.fname);
		}
	}
	f_closedir (&Dir);
	for (unsigned i = 0; i < nDoomed; i++)
	{
		char Path[96];
		strcpy (Path, "SD:/sysex/voice/");
		strcat (Path, Doomed[i]);
		f_unlink (Path);
	}
}

static void Reboot (u32 nState, u32 nImageCrc)
{
	TBootInfo Info = BootInfoRead ();
	Info.nState = nState;
	Info.nImageCrc = nImageCrc;
	BootInfoWrite (Info);
	g_Stub.bReboot = TRUE;
}

CStubServer::CStubServer (CNetSubSystem *pNetSubSystem, u16 usPort, CSocket *pSocket)
:	CHTTPDaemon (pNetSubSystem, pSocket, 10000, usPort, MAX_UPLOAD, 20),
	m_usPort (usPort)
{
}

CHTTPDaemon *CStubServer::CreateWorker (CNetSubSystem *pNetSubSystem, CSocket *pSocket)
{
	return new CStubServer (pNetSubSystem, m_usPort, pSocket);
}

void CStubServer::Upload (const char *pPath, const char *pParams, CString *pReply)
{
	const char *pHeader;
	const u8 *pData;
	unsigned nLength;
	if (g_Stub.bReboot)
	{
		*pReply = "REJECTED: already restarting";
		return;
	}
	if (!GetMultipartFormPart (&pHeader, &pData, &nLength))
	{
		*pReply = "REJECTED: no file";
		return;
	}

	if (strcmp (pPath, "/voice-delete") == 0)		// remove one bank file from the card's sysex/voice folder
	{
		char Name[64], Path[96];
		unsigned n = 0;
		if (!FileName (pParams, Name, sizeof Name) || (n = strlen (Name)) < 5 || strcasecmp (Name + n - 4, ".syx") != 0)
		{
			*pReply = "REJECTED: use ?name=FILE.syx";
			return;
		}
		strcpy (Path, "SD:/sysex/voice/");
		strcat (Path, Name);
		*pReply = f_unlink (Path) == FR_OK ? "DELETED" : "REJECTED: no such file";
		return;
	}

	if (strcmp (pPath, "/voice") == 0)		// a DX7 voice bank (.syx) for the card's sysex/voice folder
	{
		char Name[64], Path[96];
		unsigned n = 0;
		if (!FileName (pParams, Name, sizeof Name) || (n = strlen (Name)) < 5 || strcasecmp (Name + n - 4, ".syx") != 0)
		{
			*pReply = "REJECTED: use ?name=FILE.syx (letters, digits . _ -)";
			return;
		}
		if (nLength > 32768)
		{
			*pReply = "REJECTED: too big for a voice bank";
			return;
		}
		f_mkdir ("SD:/sysex");				// both may exist already
		f_mkdir ("SD:/sysex/voice");
		strcpy (Path, "SD:/sysex/voice/");
		strcat (Path, Name);
		if (!SaveFile ("SD:/upload.new", pData, nLength))
		{
			*pReply = "REJECTED: writing to the card failed";
			return;
		}
		f_unlink (Path);
		RemoveSameNumber (Name);			// the bank number is the file's number: one file each
		*pReply = f_rename ("SD:/upload.new", Path) == FR_OK ? "SAVED" : "REJECTED: rename failed";
		return;
	}

	if (strcmp (pPath, "/file") == 0)
	{
		char Name[64], Path[80];
		if (!FileName (pParams, Name, sizeof Name))
		{
			*pReply = "REJECTED: use ?name=FILE (letters, digits . _ - ; not .img)";
			return;
		}
		strcpy (Path, "SD:/");
		strcat (Path, Name);
		if (!SaveFile ("SD:/upload.new", pData, nLength))
		{
			*pReply = "REJECTED: writing to the card failed";
			return;
		}
		f_unlink (Path);
		*pReply = f_rename ("SD:/upload.new", Path) == FR_OK ? "SAVED" : "REJECTED: rename failed";
		return;
	}

	// everything else is a kernel: every Circle AArch64 image starts with the same instruction as this one
	if (   nLength < MIN_IMAGE_SIZE || nLength > KERNEL_MAX_SIZE
	    || memcmp (pData, (const void *) MEM_KERNEL_START, 4) != 0)
	{
		*pReply = "REJECTED: not a kernel image";
		return;
	}
	u32 nCrc = Crc32 (pData, nLength);

	if (strcmp (pPath, "/run") == 0)
	{
		if (!SaveFile ("SD:/trial.img", pData, nLength))
		{
			*pReply = "REJECTED: writing to the card failed";
			return;
		}
		Reboot (BootPending, nCrc);
		*pReply = "ACCEPTED: running it once; the card's MiniDexed is not changed";
	}
	else if (strcmp (pPath, "/install") == 0)
	{
		if (BootInfoRead ().nConfirmedCrc != nCrc)
		{
			*pReply = "REJECTED: this image has not run and confirmed itself (deploy it first)";
		}
		else if (!Replace ("SD:/minidexed.img", "SD:/minidexed.bak", pData, nLength))
		{
			*pReply = "REJECTED: writing to the card failed";
		}
		else
		{
			BootLog ("installed minidexed.img (%u bytes)", nLength);
			Reboot (BootNone, 0);
			*pReply = "INSTALLED: starting it from the card; the previous one is minidexed.bak";
		}
	}
	else	// /install-stub
	{
		if (!g_Stub.bOnTrial || !g_Stub.bConfirmed || !Contains (pData, nLength, g_BuildStamp))
		{
			*pReply = "REJECTED: only the stub running now from RAM can be installed";
		}
		else if (!Replace ("SD:/kernel8.img", "SD:/kernel8.bak", pData, nLength))
		{
			*pReply = "REJECTED: writing to the card failed";
		}
		else
		{
			BootLog ("installed the stub (%u bytes)", nLength);
			Reboot (BootStay, 0);
			*pReply = "INSTALLED: restarting into the new stub; the previous one is kernel8.bak";
		}
	}
}

THTTPStatus CStubServer::GetContent (const char *pPath, const char *pParams, const char *pFormData,
				     u8 *pBuffer, unsigned *pLength, const char **ppContentType)
{
	CString Reply;
	boolean bConfirm = strstr (pFormData, "confirm=1") != 0;

	if (strcmp (pPath, "/") == 0 || strcmp (pPath, "/status") == 0)
	{
		FILINFO Info;
		Reply.Format ("stub build %s | source %s | trial %s | card app %s | %s | up %us",
			      g_BuildStamp + sizeof STAMP_PREFIX - 1, g_Stub.bOnTrial ? "ram" : "card",
			      !g_Stub.bOnTrial ? "no" : g_Stub.bConfirmed ? "confirmed" : "pending",
			      f_stat ("SD:/minidexed.img", &Info) == FR_OK ? "yes" : "no",
			      g_Stub.pReason, CTimer::Get ()->GetUptime ());
	}
	else if (strcmp (pPath, "/log") == 0)
	{
		unsigned nLength = 0;
		u8 *pLog = LoadFile ("SD:/BOOT.LOG", &nLength);
		if (pLog == 0 || nLength > *pLength)
		{
			delete [] pLog;
			return HTTPNotFound;
		}
		memcpy (pBuffer, pLog, nLength);
		delete [] pLog;
		*pLength = nLength;
		*ppContentType = "text/plain";
		return HTTPOK;
	}
	else if (   strcmp (pPath, "/run") == 0 || strcmp (pPath, "/install") == 0
		 || strcmp (pPath, "/install-stub") == 0 || strcmp (pPath, "/file") == 0 || strcmp (pPath, "/voice") == 0 || strcmp (pPath, "/voice-delete") == 0)
	{
		Upload (pPath, pParams, &Reply);
	}
	else if (strcmp (pPath, "/reboot") == 0)
	{
		if (bConfirm)
		{
			Reboot (BootNone, 0);
		}
		Reply = bConfirm ? "REBOOTING" : "NOT REBOOTED: send confirm=1 by POST";
	}
	else if (strcmp (pPath, "/rollback") == 0)
	{
		FILINFO Info;
		if (!bConfirm || f_stat ("SD:/minidexed.bak", &Info) != FR_OK)
		{
			Reply = "REJECTED: send confirm=1 by POST; needs minidexed.bak";
		}
		else
		{
			f_unlink ("SD:/upload.new");
			f_rename ("SD:/minidexed.img", "SD:/upload.new");
			f_rename ("SD:/minidexed.bak", "SD:/minidexed.img");
			f_rename ("SD:/upload.new", "SD:/minidexed.bak");
			BootLog ("rolled back to the previous minidexed.img");
			Reboot (BootNone, 0);
			Reply = "ROLLED BACK";
		}
	}
	else
	{
		return HTTPNotFound;
	}

	Reply.Append ("\n");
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
