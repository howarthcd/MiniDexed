//
// updateweb.cpp
//
#include "updateweb.h"
#include "../bootguard.h"
#include "../tfttouchdevice.h"
#include <stdlib.h>
#include <circle/string.h>
#include <circle/util.h>
#include <circle/cputhrottle.h>
#include "../minidexed.h"
#include "../sysexfileloader.h"
#include <fatfs/ff.h>
#include <string>

static CMiniDexed *s_pSynth = 0;

void CUpdateWeb::SetSynth (CMiniDexed *pSynth)
{
	s_pSynth = pSynth;
}

static const char s_Page[] = R"PAGE(<!DOCTYPE html><meta charset=utf-8><meta name=viewport content="width=device-width,initial-scale=1"><title>MiniDexed</title>
<style>body{font:15px sans-serif;background:#111;color:#eee;margin:1em;max-width:720px}h3{margin:1.2em 0 .4em;color:#9ab}
.r{margin:.4em 0;padding:.4em;background:#1c2230;border-radius:6px}button,select,input{font:inherit;background:#26304a;color:#eee;border:1px solid #456;border-radius:4px;padding:.2em .5em}
input[type=number]{width:5em}input[type=range]{width:8em;padding:0}a{color:#7bf}canvas{width:100%;image-rendering:pixelated;border:1px solid #456;background:#000}</style>
<h2>MiniDexed</h2><div id=st></div>
<h3>Screen</h3><canvas id=cv width=480 height=320></canvas><div><button onclick=shot()>Refresh screen</button></div>
<h3>Tone generators</h3><div id=tg></div><div id=pk></div><button onclick="q('/api/save').then(m=>msg(m.ok?'Saved to performance.ini':'Not saved: no performance folder'))">Save as default</button>
<h3>Performance</h3><select id=pf onchange="q('/api/perf?id='+this.value).then(()=>setTimeout(ld,2500))"></select>
<h3>Touch and screen</h3><div class=r id=cf></div><button onclick=sv()>Save to minidexed.ini</button> <button onclick="fetch('/reboot',{method:'POST',body:'confirm=1'}).then(()=>msg('Restarting...'))">Restart</button>
<p id=m></p>
<script>
const $=i=>document.getElementById(i),q=async u=>(await fetch(u)).json(),msg=t=>$('m').textContent=t;let S,B;
const cl=v=>v>16?'off':v==16?'omni':'ch '+(v+1);
const opt=(a,s)=>a.map(([v,t])=>`<option value=${v}${v==s?' selected':''}>${t}</option>`).join('');
const chs=[[17,'off'],[16,'omni']].concat([...Array(16).keys()].map(i=>[i,'ch '+(i+1)]));
async function ld(){S=await q('/api/state');$('st').textContent=`${S.status} | ${S.temp} °C, ${S.mhz} MHz, late sound refills: ${S.late}`;
$('tg').innerHTML=S.tg.map((t,i)=>`<div class=r><b>TG${i+1}</b> <select onchange=st(${i},'ch',this.value)>${opt(chs,t.ch)}</select> vol <input type=range min=0 max=127 value=${t.vol} onchange=st(${i},'vol',this.value)> <a href=# onclick="pick(${i});return false">${t.bn} / ${t.vn}</a></div>`).join('');
$('cf').innerHTML=`voice swipe px <input type=number id=sw value=${S.cf.swipe}> hold to repeat ms <input type=number id=lg value=${S.cf.long}><span hidden><input id=rp value=${S.cf.repeat}><input id=db value=${S.cf.dbl}></span> orientation <select id=or onchange=ori()>${opt([[0,'Landscape'],[1,'Landscape, upside down'],[2,'Portrait'],[3,'Portrait, upside down']],S.cf.port*2+S.cf.rot)}</select> long lists <select id=ls onchange=lst()>${opt([[0,'Up / down buttons'],[1,'Swipe']],S.cf.list)}</select>`;
const p=await q('/api/perfs');$('pf').innerHTML=opt(p.p.map((n,i)=>[i,n]),p.cur)}
const st=(i,p,v)=>q(`/api/set?tg=${i}&p=${p}&v=${v}`).then(ld);
async function pick(i){if(!B)B=(await q('/api/banks')).b;const t=S.tg[i];
$('pk').innerHTML=`<div class=r>TG${i+1} voice: <select id=pb>${opt(B,t.bank)}</select> <select id=pv></select></div>`;
$('pb').onchange=()=>pv(i,t.prog);$('pv').onchange=()=>st(i,'prog',$('pv').value).then(()=>$('pk').innerHTML='');pv(i,t.prog)}
async function pv(i,pg){const b=$('pb').value;await st(i,'bank',b);const v=(await q('/api/voices?bank='+b)).v;$('pv').innerHTML=opt(v.map((n,k)=>[k,n]),pg)}
function ori(){sv('Orientation saved. Restarting...',1)}
function lst(){sv('List control saved. Restarting...',1)}
function sv(t,r){q(`/api/ini?swipe=${$('sw').value}&repeat=${$('rp').value}&long=${$('lg').value}&dbl=${$('db').value}&rot=${$('or').value&1}&port=${$('or').value>>1}&list=${$('ls').value}`).then(m=>{if(!m.ok)return msg('Could not write minidexed.ini');if(r)fetch('/reboot',{method:'POST',body:'confirm=1'});msg(t||'Saved. Restart to apply.')})}
async function shot(){const z=await(await fetch('/screensize')).json(),W=z.w,H=z.h,n=W*8,cv=$('cv');if(!W)return;if(cv.width!=W){cv.width=W;cv.height=H}
const c=cv.getContext('2d'),d=c.createImageData(W,16);
for(let r=0;r<H/16;r++){for(let h=0;h<2;h++){const a=new Uint8Array(await(await fetch(`/screen?row=${r}&half=${h}`)).arrayBuffer());
for(let k=0;k<n;k++){const v=a[2*k]<<8|a[2*k+1],o=(h*n+k)*4;d.data[o]=(v>>11&31)*255/31;d.data[o+1]=(v>>5&63)*255/63;d.data[o+2]=(v&31)*255/31;d.data[o+3]=255}}c.putImageData(d,0,r*16)}}
ld();shot()
</script>)PAGE";

// Appends to the reply buffer; stops quietly when it is full (Ok () then says so).
class CReply
{
public:
	CReply (u8 *pBuffer, unsigned nSize) : m_pBuffer ((char *) pBuffer), m_nSize (nSize), m_nLength (0), m_bFull (false) {}
	void Add (const char *pText)
	{
		while (*pText != '\0') Put (*pText++);
	}
	void Add (int nValue)
	{
		char Text[16];
		snprintf (Text, sizeof Text, "%d", nValue);
		Add (Text);
	}
	void AddString (const std::string &rText)		// a JSON string
	{
		Put ('"');
		for (size_t i = 0; i < rText.length (); i++)
		{
			unsigned char c = (unsigned char) rText[i];
			if (c == '"' || c == '\\') { Put ('\\'); Put ((char) c); }
			else if (c >= 32 && c < 127) Put ((char) c);
			else Put (' ');
		}
		Put ('"');
	}
	boolean Ok (void) const { return !m_bFull; }
	unsigned Length (void) const { return m_nLength; }
private:
	void Put (char c)
	{
		if (m_nLength < m_nSize) m_pBuffer[m_nLength++] = c;
		else m_bFull = true;
	}
private:
	char *m_pBuffer;
	unsigned m_nSize, m_nLength;
	boolean m_bFull;
};

// Value of "key=123" among the &-separated parameters.
static boolean GetParam (const char *pParams, const char *pKey, int *pValue)
{
	unsigned nKey = strlen (pKey);
	for (const char *p = pParams; p != 0 && *p != '\0'; )
	{
		if (strncmp (p, pKey, nKey) == 0 && p[nKey] == '=')
		{
			*pValue = (int) strtol (p + nKey + 1, 0, 10);
			return TRUE;
		}
		while (*p != '\0' && *p != '&') p++;
		if (*p == '&') p++;
	}
	return FALSE;
}

// Sets "Key=value" in SD:/minidexed.ini, keeping the rest of the line and the file as they are.
static char s_Ini[16384];

static boolean SetIniValues (const char *const *ppKeys, const int *pValues, unsigned nCount)
{
	FIL File;
	if (f_open (&File, "SD:/minidexed.ini", FA_READ) != FR_OK)
	{
		return FALSE;
	}
	UINT nRead = 0;
	FRESULT Result = f_read (&File, s_Ini, sizeof s_Ini - 256, &nRead);
	f_close (&File);
	if (Result != FR_OK || nRead >= sizeof s_Ini - 256)
	{
		return FALSE;
	}
	s_Ini[nRead] = '\0';

	for (unsigned i = 0; i < nCount; i++)
	{
		char Line[48];
		snprintf (Line, sizeof Line, "%s=%d", ppKeys[i], pValues[i]);
		unsigned nKey = strlen (ppKeys[i]);

		char *pAt = 0;
		for (char *p = s_Ini; *p != '\0'; )		// a line that starts with "Key="
		{
			if (strncmp (p, ppKeys[i], nKey) == 0 && p[nKey] == '=')
			{
				pAt = p;
				break;
			}
			while (*p != '\0' && *p != '\n') p++;
			if (*p == '\n') p++;
		}

		unsigned nLen = strlen (s_Ini);
		if (pAt != 0)
		{
			char *pEnd = pAt + nKey + 1;
			while (*pEnd == '-' || (*pEnd >= '0' && *pEnd <= '9')) pEnd++;	// the old number
			unsigned nNew = strlen (Line);
			if (nLen + nNew + 1 >= sizeof s_Ini) return FALSE;
			memmove (pAt + nNew, pEnd, strlen (pEnd) + 1);
			memcpy (pAt, Line, nNew);
		}
		else
		{
			if (nLen + strlen (Line) + 3 >= sizeof s_Ini) return FALSE;
			strcat (s_Ini, "\r\n");
			strcat (s_Ini, Line);
			strcat (s_Ini, "\r\n");
		}
	}

	if (f_open (&File, "SD:/minidexed.ini", FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
	{
		return FALSE;
	}
	UINT nWritten = 0;
	Result = f_write (&File, s_Ini, strlen (s_Ini), &nWritten);
	f_close (&File);
	return Result == FR_OK && nWritten == strlen (s_Ini);
}

static int GetIniValue (const char *pKey, int nDefault)
{
	FIL File;
	if (f_open (&File, "SD:/minidexed.ini", FA_READ) != FR_OK)
	{
		return nDefault;
	}
	UINT nRead = 0;
	f_read (&File, s_Ini, sizeof s_Ini - 1, &nRead);
	f_close (&File);
	s_Ini[nRead] = '\0';

	unsigned nKey = strlen (pKey);
	for (char *p = s_Ini; *p != '\0'; )
	{
		if (strncmp (p, pKey, nKey) == 0 && p[nKey] == '=')
		{
			return (int) strtol (p + nKey + 1, 0, 10);
		}
		while (*p != '\0' && *p != '\n') p++;
		if (*p == '\n') p++;
	}
	return nDefault;
}

// The JSON API and the page. Returns FALSE when the path is not one of ours.
static boolean ApiContent (const char *pPath, const char *pParams, u8 *pBuffer, unsigned *pLength,
			   const char **ppContentType, CBootGuard *pGuard)
{
	CReply R (pBuffer, *pLength);
	*ppContentType = "application/json";
	int nValue = 0, nTG = 0;

	if (strcmp (pPath, "/") == 0)
	{
		if (sizeof s_Page - 1 > *pLength) return FALSE;
		memcpy (pBuffer, s_Page, sizeof s_Page - 1);
		*pLength = sizeof s_Page - 1;
		*ppContentType = "text/html; charset=utf-8";
		return TRUE;
	}

	if (strncmp (pPath, "/api/", 5) != 0)
	{
		return FALSE;
	}
	const char *pApi = pPath + 5;

	if (s_pSynth == 0)
	{
		R.Add ("{\"ok\":false}");
	}
	else if (strcmp (pApi, "state") == 0)
	{
		CString Status;
		pGuard->GetStatus (&Status);
		CSysExFileLoader *pLoader = s_pSynth->GetSysExFileLoader ();
		R.Add ("{\"status\":");
		R.AddString ((const char *) Status);
		R.Add (",\"temp\":");			// the processor: degrees C, MHz, late sound refills
		R.Add ((int) CCPUThrottle::Get ()->GetTemperature ());
		R.Add (",\"mhz\":");
		R.Add ((int) (CCPUThrottle::Get ()->GetClockRate () / 1000000));
		R.Add (",\"late\":");
		R.Add ((int) s_pSynth->GetQueueEmptyCount ());
		R.Add (",\"tg\":[");
		for (unsigned i = 0; i < s_pSynth->GetToneGenerators (); i++)
		{
			unsigned nBank = (unsigned) s_pSynth->GetTGParameter (CMiniDexed::TGParameterVoiceBank, i);
			R.Add (i ? ",{\"ch\":" : "{\"ch\":");
			R.Add (s_pSynth->GetTGParameter (CMiniDexed::TGParameterMIDIChannel, i));
			R.Add (",\"vol\":");
			R.Add (s_pSynth->GetTGParameter (CMiniDexed::TGParameterVolume, i));
			R.Add (",\"bank\":");
			R.Add ((int) nBank);
			R.Add (",\"prog\":");
			R.Add (s_pSynth->GetTGParameter (CMiniDexed::TGParameterProgram, i));
			R.Add (",\"bn\":");
			R.AddString (pLoader != 0 ? pLoader->GetBankName (nBank) : std::string ());
			R.Add (",\"vn\":");
			R.AddString (s_pSynth->GetVoiceName (i));
			R.Add ("}");
		}
		R.Add ("],\"cf\":{\"swipe\":");
		R.Add (GetIniValue ("TouchSwipePixels", 40));
		R.Add (",\"repeat\":");
		R.Add (GetIniValue ("TouchRepeatPixels", 80));
		R.Add (",\"long\":");
		R.Add (GetIniValue ("LongPressTimeout", 500));
		R.Add (",\"dbl\":");
		R.Add (GetIniValue ("DoubleClickTimeout", 300));
		R.Add (",\"rot\":");
		R.Add (GetIniValue ("TFTRotate180", 0));
		R.Add (",\"port\":");
		R.Add (GetIniValue ("TFTPortrait", 0));
		R.Add (",\"list\":");
		R.Add (GetIniValue ("TFTListSwipe", 0));
		R.Add ("}}");
	}
	else if (strcmp (pApi, "set") == 0)
	{
		const char *pParam = strstr (pParams, "p=");
		int nParam = -1;
		if (pParam != 0)
		{
			pParam += 2;
			nParam = strncmp (pParam, "ch", 2) == 0 ? CMiniDexed::TGParameterMIDIChannel
			       : strncmp (pParam, "vol", 3) == 0 ? CMiniDexed::TGParameterVolume
			       : strncmp (pParam, "pan", 3) == 0 ? CMiniDexed::TGParameterPan
			       : strncmp (pParam, "bank", 4) == 0 ? CMiniDexed::TGParameterVoiceBank
			       : strncmp (pParam, "prog", 4) == 0 ? CMiniDexed::TGParameterProgram : -1;
		}
		if (nParam >= 0 && GetParam (pParams, "tg", &nTG) && GetParam (pParams, "v", &nValue)
		    && nTG >= 0 && nTG < (int) s_pSynth->GetToneGenerators () && nValue >= 0 && nValue <= 16383)
		{
			if (nParam == CMiniDexed::TGParameterVolume || nParam == CMiniDexed::TGParameterPan) nValue &= 127;
			if (nParam == CMiniDexed::TGParameterProgram) nValue &= 31;
			if (nParam == CMiniDexed::TGParameterMIDIChannel && nValue > 17) nValue = 17;
			s_pSynth->SetTGParameter ((CMiniDexed::TTGParameter) nParam, nValue, (unsigned) nTG);
			R.Add ("{\"ok\":true}");
		}
		else
		{
			R.Add ("{\"ok\":false}");
		}
	}
	else if (strcmp (pApi, "tap") == 0)	// /api/tap?x=&y=[&dx=][&dy=][&ms=]: a touch at a pixel as shown (hold: ms=700; drag: dy=-150, ms=400)
	{
		int nX = 0, nY = 0, nDx = 0, nDy = 0, nMs = 60;
		boolean bOk = GetParam (pParams, "x", &nX) && GetParam (pParams, "y", &nY);
		GetParam (pParams, "dx", &nDx);
		GetParam (pParams, "dy", &nDy);
		GetParam (pParams, "ms", &nMs);
		R.Add (   bOk && nMs > 0 && CTFTTouchDevice::InjectTouch (nX, nY, nDx, nDy, (unsigned) nMs)
		       ? "{\"ok\":true}" : "{\"ok\":false}");
	}
	else if (strcmp (pApi, "touch") == 0)	// /api/touch?p=x,y,x,y,...&ms=: a finger along a path (up to 16 points)
	{
		int XY[2 * CTFTTouchDevice::MaxInjectPoints];
		unsigned n = 0;
		int nMs = 300;
		GetParam (pParams, "ms", &nMs);
		const char *p = strstr (pParams != 0 ? pParams : "", "p=");
		while (p != 0 && (p == pParams || p[-1] == '&') == FALSE)
		{
			p = strstr (p + 2, "p=");
		}
		if (p != 0)
		{
			p += 2;
			while (n < 2 * CTFTTouchDevice::MaxInjectPoints && *p != '\0' && *p != '&')
			{
				char *pEnd;
				XY[n++] = (int) strtol (p, &pEnd, 10);
				if (pEnd == p)
				{
					n = 0;
					break;
				}
				p = *pEnd == ',' || *pEnd == ';' ? pEnd + 1 : pEnd;
			}
		}
		R.Add (   n >= 2 && n % 2 == 0 && nMs > 0
		       && CTFTTouchDevice::InjectPath (XY, n / 2, (unsigned) nMs) ? "{\"ok\":true}" : "{\"ok\":false}");
	}
	else if (strcmp (pApi, "save") == 0)
	{
		R.Add (s_pSynth->SavePerformance (true) ? "{\"ok\":true}" : "{\"ok\":false}");
	}
	else if (strcmp (pApi, "banks") == 0)
	{
		CSysExFileLoader *pLoader = s_pSynth->GetSysExFileLoader ();
		R.Add ("{\"b\":[");
		boolean bFirst = TRUE;
		for (unsigned nBank = 0; pLoader != 0 && nBank <= pLoader->GetNumHighestBank () && R.Ok () && R.Length () < 7500; nBank++)
		{
			if (!pLoader->IsValidBank (nBank)) continue;
			R.Add (bFirst ? "[" : ",[");
			bFirst = FALSE;
			R.Add ((int) nBank);
			R.Add (",");
			R.AddString (pLoader->GetBankName (nBank));
			R.Add ("]");
		}
		R.Add ("]}");
	}
	else if (strcmp (pApi, "voices") == 0)
	{
		CSysExFileLoader *pLoader = s_pSynth->GetSysExFileLoader ();
		R.Add ("{\"v\":[");
		if (pLoader != 0 && GetParam (pParams, "bank", &nValue) && nValue >= 0)
		{
			for (unsigned i = 0; i < CSysExFileLoader::VoicesPerBank; i++)
			{
				if (i) R.Add (",");
				R.AddString (pLoader->GetVoiceName ((unsigned) nValue, i));
			}
		}
		R.Add ("]}");
	}
	else if (strcmp (pApi, "perfs") == 0)
	{
		R.Add ("{\"cur\":");
		R.Add ((int) s_pSynth->GetActualPerformanceID ());
		R.Add (",\"p\":[");
		for (unsigned i = 0; i <= s_pSynth->GetLastPerformance () && R.Ok () && R.Length () < 7500; i++)
		{
			if (i) R.Add (",");
			R.AddString (s_pSynth->GetPerformanceName (i));
		}
		R.Add ("]}");
	}
	else if (strcmp (pApi, "perf") == 0)
	{
		R.Add (GetParam (pParams, "id", &nValue) && nValue >= 0 && s_pSynth->SetNewPerformance ((unsigned) nValue)
		       ? "{\"ok\":true}" : "{\"ok\":false}");
	}
	else if (strcmp (pApi, "ini") == 0)
	{
		static const char *const Keys[] = { "TouchSwipePixels", "TouchRepeatPixels", "LongPressTimeout", "DoubleClickTimeout", "TFTRotate180", "TFTPortrait", "TFTListSwipe" };
		static const char *const Names[] = { "swipe", "repeat", "long", "dbl", "rot", "port", "list" };
		int Values[7];
		boolean bOk = TRUE;
		for (unsigned i = 0; i < 7; i++)
		{
			bOk = bOk && GetParam (pParams, Names[i], &Values[i]) && Values[i] >= 0 && Values[i] <= 100000;
		}
		R.Add (bOk && SetIniValues (Keys, Values, 7) ? "{\"ok\":true}" : "{\"ok\":false}");
	}
	else
	{
		return FALSE;
	}

	if (!R.Ok ())
	{
		return FALSE;
	}
	*pLength = R.Length ();
	return TRUE;
}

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

	if (ApiContent (pPath, pParams, pBuffer, pLength, ppContentType, pGuard))
	{
		return HTTPOK;
	}

	boolean bStub = strcmp (pPath, "/stub") == 0;
	if (strcmp (pPath, "/status") == 0)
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
	else if (strcmp (pPath, "/screensize") == 0)
	{
		// the screen as shown (portrait: taller than wide), for the page and tonivo/screenshot.py; /api/tap uses these pixels
		Reply.Format ("{\"w\":%u,\"h\":%u}", CTFTTouchDevice::GetWidth (), CTFTTouchDevice::GetHeight ());
	}
	else if (strcmp (pPath, "/screen") == 0)
	{
		// /screen?row=N&half=H: lines 8 * (2N + H) to +7 of the picture last sent, RGB565 high byte first (tools/screenshot.py)
		const char *pRow = strstr (pParams, "row=");
		const char *pHalf = strstr (pParams, "half=");
		unsigned nFirst = (pRow ? (unsigned) strtoul (pRow + 4, 0, 10) * 16 : 0) + (pHalf && pHalf[5] == '1' ? 8 : 0);
		unsigned nBytes = CTFTTouchDevice::GetWidth () * 8 * 2;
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
