//
// bootinfo.cpp
//
#include "bootinfo.h"
#include <circle/synchronize.h>

#define BOOT_INFO	((volatile TBootInfo *) 0x7E000)	// the kernel starts at 0x80000
#define CHECK_SEED	0x4D44544EU

static u32 Check (const TBootInfo &rInfo)
{
	return CHECK_SEED ^ rInfo.nState ^ (rInfo.nSource << 1) ^ rInfo.nImageCrc ^ (rInfo.nConfirmedCrc << 3);
}

TBootInfo BootInfoRead (void)
{
	TBootInfo Info;
	Info.nState = BOOT_INFO->nState;
	Info.nSource = BOOT_INFO->nSource;
	Info.nImageCrc = BOOT_INFO->nImageCrc;
	Info.nConfirmedCrc = BOOT_INFO->nConfirmedCrc;
	Info.nCheck = BOOT_INFO->nCheck;
	if (Info.nCheck != Check (Info))
	{
		Info.nState = BootNone;
		Info.nSource = Info.nImageCrc = Info.nConfirmedCrc = 0;
	}
	return Info;
}

void BootInfoWrite (TBootInfo Info)
{
	BOOT_INFO->nState = Info.nState;
	BOOT_INFO->nSource = Info.nSource;
	BOOT_INFO->nImageCrc = Info.nImageCrc;
	BOOT_INFO->nConfirmedCrc = Info.nConfirmedCrc;
	BOOT_INFO->nCheck = Check (Info);
	CleanAndInvalidateDataCacheRange ((uintptr) BOOT_INFO, sizeof (TBootInfo));
	DataSyncBarrier ();
}

u32 Crc32 (const void *pData, unsigned nLength)
{
	const u8 *p = (const u8 *) pData;
	u32 nCrc = 0xFFFFFFFF;
	while (nLength--)
	{
		nCrc ^= *p++;
		for (unsigned i = 0; i < 8; i++)
		{
			nCrc = (nCrc & 1) ? 0xEDB88320U ^ (nCrc >> 1) : nCrc >> 1;
		}
	}
	return nCrc ^ 0xFFFFFFFF;
}
