#include <pspsdk.h>
#include <pspkernel.h>
#include <pspdebug.h>
#include <pspctrl.h>
#include <pspsuspend.h>
#include <psppower.h>
#include <pspreg.h>
#include <psprtc.h>
#include <psputils.h>
#include <pspwlan.h>
#include <psploadcore.h>
#include <psploadcore.h>
#include <systemctrl.h>
#include <kubridge.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>

#include <systemctrl.h>
#include <pspipl_update.h>
#include <vlf.h>

#include "dcman.h"
#include "main.h"
#include "nandoperations.h"
#include "idstools.h"
#include "idsregeneration.h"



extern u8 *big_buffer;
extern int status, progress_text, progress_bar;

int lastids_sel;
int selectreg_text;
int macskip_text;
int mactext;
int regiontext;
int macrandom;
int selectedregion;
static int region_page;
static int region_create_flow;

SceUID mac_thid = -1;
u8 macaddress[6];

static u32 GetSelectedRegionCode(void)
{
    switch (selectedregion)
    {
        case 0: return 5;  // Europe
        case 1: return 3;  // Japan
        case 2: return 4;  // America
        case 3: return 6;  // Korea
        case 4: return 7;  // United Kingdom
        case 5: return 8;  // Latin America
        case 6: return 9;  // Oceania/Australia
        case 7: return 10; // China (DVD Region 6)
        case 8: return 12; // Russia
        default: return 5;
    }
}
void *waiticon;
char error_msg[256];


void SelectRegionPage(int nextpage);
void MacPage();
void PreCreateIdsPage();
int OnBackToNOFromIT(int enter);

static int LoadRegeneration()
{    
    SceUID mod = sceKernelLoadModule(IDSREG_PRX_FLASH, 0, NULL);
    if (mod < 0 && mod != SCE_KERNEL_ERROR_EXCLUSIVE_LOAD)
        return mod;

    if (mod >= 0)
    {
        mod = sceKernelStartModule(mod, 0, NULL, NULL, NULL);
        if (mod < 0)
        	return mod;
    }
    
    return 0;
}


int AddWaitIcon(void *param)
{
    vlfGuiAddWaitIcon(&waiticon);
    
    return VLF_EV_RET_REMOVE_HANDLERS;
}

int RemoveWaitIcon(void *param)
{
    vlfGuiRemoveShadowedPicture(waiticon);

    return VLF_EV_RET_REMOVE_HANDLERS;
}

int OnIdsCreateError(void *param)
{
    vlfGuiMessageDialog(error_msg, VLF_MD_TYPE_ERROR | VLF_MD_BUTTONS_NONE);

    vlfGuiRemoveText(status);
    vlfGuiRemoveText(progress_text);
    vlfGuiRemoveProgressBar(progress_bar);

    progress_bar = -1;
    progress_text = -1;
    status = -1;

    dcSetCancelMode(0);
    IdStorageMenu(0);

    return VLF_EV_RET_REMOVE_HANDLERS;
}

void IdsCreateError(char *fmt, ...)
{
    va_list list;
    
    va_start(list, fmt);
    vsprintf(error_msg, fmt, list);
    va_end(list);

    dcIdStorageFlush();
    vlfGuiAddEventHandler(0, -1, OnIdsCreateError, NULL);
    sceKernelExitDeleteThread(0);
}

int OnBackFromCreateIDS(int enter)
{
    if (!enter)
    {
        vlfGuiRemoveText(status);
        status = -1;
        vlfGuiCancelBottomDialog();
        IdStorageMenu(0);
    }
    
    return VLF_EV_RET_NOTHING;
}

int OnCreateIdsComplete(void *param)
{
    vlfGuiRemoveProgressBar(progress_bar);
    vlfGuiRemoveText(progress_text);

    progress_bar = -1;
    progress_text = -1;

    vlfGuiBottomDialog(VLF_DI_BACK, -1, 1, 0, VLF_DEFAULT, OnBackFromCreateIDS);

    SetStatus("IDStorage succesfully created.");
    vlfGuiSetTextXY(status, 240, 110);    
    vlfGuiSetTextAlignment(status, VLF_ALIGNMENT_CENTER);

    dcSetCancelMode(0);

    return VLF_EV_RET_REMOVE_HANDLERS;
}

int VerifyCertificates(u8 *buf)
{
    int i;
    int res;

    for (i = 0; i < 0x20; i++)
    {
        res = dcIdStorageReadLeaf(0x100+i, buf+(i*0x200));
        if (res < 0)
        {
        	res = dcIdStorageReadLeaf(0x120+i, buf+(i*0x200));
        	if (res < 0)
        		return res;
        }

        u8 mirror[0x200];
        res = dcIdStorageReadLeaf(0x120+i, mirror);
        if (res < 0)
        {
            return res;
        }

        if (memcmp(buf+(i*0x200), mirror, 0x200) != 0)
        {
            return (0xD0000000 | (0x100+i));
        }
    }

    u8 *certStart = &buf[0x38];
    
    for(i = 0; i < 6; i++)
    {
        res = dcKirkCmd(NULL, 0, &certStart[0xB8*i], 0xB8, 0x12);
        
        if (res	!= 0)
        {
        	return (0xC0000000 | (i << 24) | res);
        }		
    }

    return 0;
}

// PSP Go leaves that idStorageRegen does not provide, identical on four retail units.
// 0x48 is the internal storage format parameters and 0x200 its MagicGate data.
// Leaves 0x201-0x241 are blank.
static const u8 go_leaf_0048[0x200] = {
    0xfa,0x50,0x05,0xc7,0xe0,0x36,0x1f,0xe9,0x18,0xfc,0xc4,0x3a,0xb6,0xd2,0x20,0xbc,
    0x01,0x00,0x00,0x00,0x02,0x00,0x00,0x00,0x00,0xc3,0x40,0x00,0xf0,0x70,0x00,0x20,
    0x00,0x23,0xe0,0x00,0x20,0x90,0x00,0x20,0x00,0xfe,0x30,0x00,0x00,0x80,0x00,0x60,
    0x00,0x8b,0xf0,0x00,0xe0,0x00,0x00,0x30,0x00,0xbb,0x30,0x00,0x30,0x70,0x00,0x70,
    0x00,0x35,0x20,0x00,0x00,0xd0,0x00,0x20,0x00,0xb5,0x00,0x00,0x40,0xb0,0x00,0x40,
    0x00,0xb3,0x90,0x00,0x70,0xd0,0x00,0x20,0x00,0x83,0xb0,0x00,0x90,0x30,0x00,0x70,
    0x00,0xce,0x30,0x00,0x70,0x00,0x00,0x10,0x00,0xfa,0x20,0x00,0x20,0x40,0x00,0x00,
    0x00,0x97,0x80,0x00,0xd0,0xe0,0x00,0x50,0x00,0xd7,0x10,0x00,0x80,0x30,0x00,0x60,
    0x00,0xd7,0x70,0x00,0x20,0xd0,0x00,0x20,0x00,0x06,0x80,0x00,0x80,0x20,0x00,0x60,
    0x00,0xc3,0x90,0x00,0x50,0xc0,0x00,0x60,0x00,0xa2,0x50,0x00,0xa0,0xe0,0x00,0x50,
    0x00,0x5b,0x60,0x00,0xc0,0xa0,0x00,0x50,0x00,0x68,0x00,0x00,0x60,0xe0,0x00,0x40,
    0x00,0xa2,0xb0,0x00,0x90,0x20,0x00,0x60,0x00,0x57,0xc0,0x00,0xf0,0xd0,0x00,0x40,
    0x00,0xfe,0xe0,0x00,0xa0,0x00,0x00,0x20,0x00,0x93,0xd0,0x00,0x50,0xb0,0x00,0x60,
    0x00,0xed,0x20,0x00,0x70,0x10,0x00,0x50,0x00,0xea,0x70,0x00,0x60,0xb0,0x00,0x30,
    0x00,0x23,0x60,0x00,0x60,0xe0,0x00,0x70,0x00,0x08,0x00,0x00,0x50,0xb0,0x00,0x00,
    0x00,0xc6,0x60,0x00,0x00,0xe0,0x00,0x30,0x00,0xf5,0x60,0x00,0x00,0x90,0x00,0x30,
    0x02,0x00,0x00,0x00,0x40,0x78,0x02,0xf8,0x00,0x02,0x42,0x00,0x3f,0x00,0xff,0x00,
    0x01,0x00,0x06,0x00,0x40,0x00,0x00,0x00,0xc0,0xdd,0xd3,0x01,0x9f,0x0e,0x00,0x00,
    0x02,0x00,0x00,0x00,0x40,0xc0,0x00,0x50,0x00,0x09,0x80,0x00,0x80,0xa0,0x00,0x10,
    0x00,0xec,0xb0,0x00,0x90,0x60,0x00,0x30,0x00,0x81,0xf0,0x00,0x70,0xe0,0x00,0x40,
    0x00,0x6f,0x10,0x00,0xc0,0x10,0x00,0x60,0x00,0x9d,0x30,0x00,0x40,0x50,0x00,0x20,
    0x00,0x2b,0x50,0x00,0xb0,0x80,0x00,0x00,0x00,0x17,0xb0,0x00,0x40,0x40,0x00,0x20,
    0x00,0x6e,0x50,0x00,0x40,0x20,0x00,0x20,0x00,0x0a,0xb0,0x00,0x50,0x30,0x00,0x40,
    0x00,0x00,0xe0,0x00,0x80,0x00,0x00,0x10,0x00,0xd2,0x90,0x00,0x80,0xb0,0x00,0x20,
    0x01,0x00,0x00,0x00,0x40,0x05,0x02,0xf8,0x00,0x02,0x02,0x00,0x20,0x00,0x10,0x00,
    0x00,0x02,0x0f,0x00,0x40,0x00,0x00,0x00,0xc0,0xdf,0x01,0x00,0xd0,0x00,0x00,0x40,
    0x00,0x54,0x40,0x00,0x70,0xf0,0x00,0x70,0x00,0xac,0x90,0x00,0x30,0x40,0x00,0x00,
    0x00,0x52,0xe0,0x00,0xf0,0x20,0x00,0x20,0x00,0x2c,0xb0,0x00,0x30,0xc0,0x00,0x00,
    0x00,0x42,0x60,0x00,0x70,0xc0,0x00,0x00,0x00,0x1d,0x40,0x00,0x00,0x60,0x00,0x50,
    0x00,0x53,0x90,0x00,0x40,0x30,0x00,0x20,0x00,0xbd,0x90,0x00,0x40,0xc0,0x00,0x00,
    0x00,0x55,0xb0,0x00,0xf0,0xc0,0x00,0x20,0x00,0xf5,0xa0,0x00,0xd0,0x50,0x00,0x20,
    0x00,0xc8,0x80,0x00,0x00,0xc0,0x00,0x50,0x00,0x0a,0xf0,0x00,0xa0,0xc0,0x00,0x00,
};

static const u8 go_leaf_0200[0x200] = {
    0x45,0x45,0x53,0x20,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xac,0x00,0x01,0x00,0x21,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0xb0,0x00,0x00,0x01,0x04,0x00,0x01,0x00,0x27,0x00,0x00,0x00,0x00,
    0x45,0x4b,0x42,0x20,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x01,0x00,0x21,0x00,0x00,0x00,0x00,0x75,0xeb,0xfe,0xdc,0xc9,0xc2,0xd9,0x3f,
    0x72,0xc6,0xd5,0xeb,0x86,0xd9,0xa9,0x74,0xf8,0x5f,0x6f,0x21,0xde,0xbf,0x29,0x11,
    0x00,0x00,0x00,0x0c,0x00,0x00,0x00,0x20,0x00,0x00,0x00,0x34,0xa4,0x92,0x41,0x5f,
    0x80,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x12,0xa3,0xe1,0xbb,0x76,0xa2,0xb0,0x84,
    0xbf,0x14,0x2e,0x7a,0xac,0x79,0xcf,0xe9,0xf0,0x5c,0xb7,0xfe,0xde,0x3c,0x94,0x01,
    0x78,0x4a,0x71,0x8d,0x9f,0xf7,0xf4,0xb1,0x00,0x00,0x00,0x05,0x01,0x00,0x00,0x00,
    0x01,0x00,0x00,0x28,0x31,0xc2,0xdc,0xa0,0x31,0xef,0x41,0xac,0xe9,0x17,0xef,0xe7,
    0x4d,0xb4,0xde,0x6f,0x3c,0x20,0xa5,0xbd,0x32,0xa1,0xcf,0x12,0x8c,0xd4,0x09,0xc0,
    0x6b,0xce,0x57,0x8a,0xce,0x91,0x5f,0xaf,0x88,0x2b,0x5c,0x54,0xff,0xff,0xff,0xff,
    0x45,0x4b,0x42,0x32,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x01,0x00,0x27,0x00,0x02,0x02,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x58,0xf4,0x06,0x06,0x44,0x50,0xfa,0xc9,0xeb,0x8c,0x05,0x9f,0xb9,0x6b,0x21,0x16,
    0x00,0x00,0x00,0x14,0x00,0x00,0x00,0x70,0x00,0x00,0x00,0x34,0xa4,0x92,0x41,0x56,
    0x02,0x52,0x24,0xa0,0x51,0x5d,0x25,0xff,0x5c,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0xef,0x65,0x1a,0x8b,0x9c,0x23,0x73,0x6b,0xab,0xc5,0x7a,0xb4,0x5a,0x3a,0x6a,0xfa,
    0xc5,0xed,0x02,0x53,0x41,0xa6,0x21,0x0e,0x45,0x70,0x4b,0x68,0x66,0xe5,0xb2,0x9f,
    0xfe,0x2f,0x2f,0xd3,0x41,0xba,0xe0,0xfa,0x72,0xa8,0xce,0x77,0xea,0x86,0x96,0x13,
    0x63,0x4c,0x73,0x56,0x48,0x05,0x1b,0x99,0x44,0xc5,0x22,0xb5,0xab,0xf2,0x46,0x29,
    0xb2,0x6e,0xc9,0x3e,0x5f,0x97,0x03,0xc0,0x75,0x00,0xbb,0xdc,0x64,0xb4,0x79,0x29,
    0xba,0x5a,0x88,0x82,0x51,0x87,0x37,0x0b,0x42,0x07,0x85,0x9a,0x74,0x96,0xcd,0xbe,
    0xf7,0x2c,0x2b,0x89,0x77,0xbd,0x97,0xf0,0x9e,0xc6,0x6a,0x75,0x86,0x99,0x98,0x11,
    0x00,0x00,0x00,0x0d,0x01,0x00,0x00,0x00,0x01,0x00,0x00,0x28,0x2e,0x1c,0x2e,0x62,
    0x07,0x7b,0x84,0xdc,0xdd,0x99,0x1a,0x44,0x71,0xaa,0x18,0x1d,0x80,0x0d,0xb5,0xb4,
    0xa5,0xb7,0x1b,0x61,0x97,0xc6,0x58,0xe8,0x7e,0x2b,0x2d,0x04,0x3a,0x10,0xee,0x60,
    0x91,0x6d,0xed,0xb7,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,
    0x64,0x53,0xa6,0x75,0x4d,0xcb,0x70,0xf2,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
};

#define GO_LEAVES (0x241 - 0x200 + 1)

// TA-094 PSP Go
#define IS_06G(baryon) ((baryon) == 0x00323100 || (baryon) == 0x00324000)

static void CreateGoLeaves()
{
    u16 leaves[GO_LEAVES];
    int i, res;

    for (i = 0; i < GO_LEAVES; i++)
    {
        leaves[i] = 0x200 + i;
    }

    res = dcIdStorageCreateLeaf(0x48);
    if (res >= 0)
    {
        res = dcIdStorageCreateAtomicLeaves(leaves, GO_LEAVES);
    }

    if (res < 0)
    {
        IdsCreateError("Error 0x%08X creating PSP Go keys.", res);
    }

    memcpy(big_buffer, go_leaf_0048, 0x200);
    res = dcIdStorageWriteLeaf(0x48, big_buffer);
    if (res < 0)
    {
        IdsCreateError("Error 0x%08X writing key 0x0048.", res);
    }

    memcpy(big_buffer, go_leaf_0200, 0x200);
    for (i = 0; i < GO_LEAVES; i++)
    {
        res = dcIdStorageWriteLeaf(leaves[i], big_buffer);
        if (res < 0)
        {
        	IdsCreateError("Error 0x%08X writing key 0x%04X.", res, leaves[i]);
        }

        memset(big_buffer, 0, 0x200);
    }
}

static int RegenerationIndexContainsLeaf(IdsIndex *index, int n, u16 leaf)
{
    int i;

    for (i = 0; i < n; i++)
    {
        if (leaf >= index[i].keyfirst && leaf <= index[i].keyend)
        {
            return 1;
        }
    }

    return 0;
}

static int Preflight03gRegeneration(IdsIndex *index, int n)
{
    u16 leaf;

    for (leaf = 0x100; leaf <= 0x11F; leaf++)
    {
        if (!RegenerationIndexContainsLeaf(index, n, leaf))
        {
            return leaf;
        }
    }

    for (leaf = 0x120; leaf <= 0x13F; leaf++)
    {
        if (!RegenerationIndexContainsLeaf(index, n, leaf))
        {
            return leaf;
        }
    }

    return 0;
}

int idscreate_thread(SceSize args, void *argp)
{
    u8 setparam[8];
    u32 tachyon, baryon, pommel, mb, region;
    u64 fuseid;
    int i;
    IdsIndex *index;
    int n, res;

    if (LoadRegeneration() < 0)
    {
        IdsCreateError("Error loading module.");
    }
        
    for(i = 0; i < 5; i++)
    {
        if (dcSysconReceiveSetParam(1, setparam) == 0)
        {
        	break;
        }       
    }

    dcGetHardwareInfo(&tachyon, &baryon, &pommel, &mb, &fuseid, NULL, NULL);

    if (IS_06G(baryon))
    {
        IdsCreateError("Unsupported motherboard.");
    }
    
    region = GetSelectedRegionCode();

    dcSetCancelMode(1);    

    res = idsRegenerationSetup(tachyon, baryon, pommel, mb, fuseid, region, setparam);
    if (res < 0)
    {
        IdsCreateError("idsRegenerationSetup failed (0x%08X): tachyon=0x%08X baryon=0x%08X pommel=0x%08X mb=0x%08X region=%d",
            res, tachyon, baryon, pommel, mb, region);
    }

    index = (IdsIndex *)big_buffer;
    if (idsRegenerationGetIndex(index, &n) < 0)
    {
        IdsCreateError("Unsupported motherboard.");
    }

    if (kuKernelGetModel() == 2)
    {
        res = Preflight03gRegeneration(index, n);
        if (res != 0)
        {
            IdsCreateError("03g preflight failed: leaf 0x%04X is missing from the regeneration index.", res);
        }
    }

    sceKernelDelayThread(2300000);
    SetProgress(5, 1);

    SetStatus("Formatting idstorage...");
    sceKernelDelayThread(100000);

    dcIdStorageUnformat();
    res = dcIdStorageFormat();
    dcIdStorageFlush();

    if (res < 0)
    {
        IdsCreateError("Error 0x%08X formatting idstorage.", res);
    }

    sceKernelDelayThread(2300000);
    SetProgress(11, 1);

    SetStatus("Creating idstorage index...");
    sceKernelDelayThread(500000);

    for (i = 0; i < n; i++)
    {
        if (index[i].keyfirst == index[i].keyend)
        {
        	res = dcIdStorageCreateLeaf(index[i].keyfirst);
        	if (res < 0)
        	{
        		IdsCreateError("Error 0x%08X creating key 0x%04X\n", res, index[i].keyfirst);
        	}
        }
        else
        {
        	int j;
        	int m = index[i].keyend - index[i].keyfirst + 1;
        	u16 leaves[0x50];

        	if (m <= 1 || m > 0x50)
        		IdsCreateError("Ugly bug in idsRegenerationGetIndex code :P"); 

        	for (j = 0; j < m; j++)
        	{
        		leaves[j] = index[i].keyfirst + j;
        	}

        	res = dcIdStorageCreateAtomicLeaves(leaves, m);
        	if (res < 0)
        	{
        		IdsCreateError("Error 0x%08X creating keys 0x%04X-0x%04X\n", res, index[i].keyfirst, index[i].keyend);
        	}
        }
    }

    sceKernelDelayThread(2500000);
    SetProgress(17, 1);

    SetStatus("Generating certificates and UMD keys...");
    sceKernelDelayThread(300000);

    res = idsRegenerationCreateCertificatesAndUMDKeys(big_buffer);
    if (res < 0)
    {
        IdsCreateError("Error 0x%08X creating certificate&umd keys.\n", res);
    }

    for (i = 0; i < 0x20; i++)
    {
        res = dcIdStorageWriteLeaf(0x100+i, big_buffer+(0x200*i));
        if (res < 0)
        {
        	IdsCreateError("Error 0x%08X writing key 0x%04X.\n", res, 0x100+i);
        }

        res = dcIdStorageWriteLeaf(0x120+i, big_buffer+(0x200*i));
        if (res < 0)
        {
        	IdsCreateError("Error 0x%08X writing key 0x%04X.\n", res, 0x120+i);
        }
    }

    res = dcIdStorageFlush();
    if (res < 0)
    {
        IdsCreateError("sceIdStorageFlush failed: 0x%08X.\n", res);
    }

    sceKernelDelayThread(2500000);
    SetProgress(23, 1);

    SetStatus("Verifying certificates...");
    sceKernelDelayThread(400000);

    res = VerifyCertificates(big_buffer);
    if (res < 0)
    {
        IdsCreateError("Certificates verification failed (0x%08X).", res);
    }

    sceKernelDelayThread(2500000);
    SetProgress(28, 1);

    SetStatus("Creating other keys...");
    sceKernelDelayThread(800000);

    if (idsRegenerationGetHwConfigKeys(big_buffer) < 0)
    {
        IdsCreateError("Error in idsRegenerationGetHwConfigKeys.");
    }

    for (i = 0; i < 3; i++)
    {
        res = dcIdStorageWriteLeaf(0x0004+i, big_buffer+(0x200*i));
        if (res < 0)
        {
        	IdsCreateError("Error 0x%08X writing key 0x%04X.\n", res, 0x0004+i);
        }
    }

    sceKernelDelayThread(800000);
    SetProgress(33, 1);

    if (idsRegenerationGetMGKeys(big_buffer) < 0)
    {
        IdsCreateError("Error in idsRegenerationGetMGKeys.");
    }

    for (i = 0; i < 0x20; i++)
    {
        res = dcIdStorageWriteLeaf(0x0010+i, big_buffer+(0x200*i));
        if (res < 0)
        {
        	IdsCreateError("Error 0x%08X writing key 0x%04X.\n", res, 0x0010+i);
        }
    }

    sceKernelDelayThread(800000);
    SetProgress(39, 1);

    if (idsRegenerationGetFactoryBadBlocksKey(big_buffer) < 0)
    {
        IdsCreateError("Error in idsRegenerationGetFactoryBadBlocksKey.");
    }

    res = dcIdStorageWriteLeaf(0x000F, big_buffer);
    if (res < 0)
    {
        IdsCreateError("Error 0x%08X writing key 0x000F.", res);
    }

    sceKernelDelayThread(700000);
    SetProgress(44, 1);

    if (idsRegenerationGetSerialKey(big_buffer) < 0)
    {
        IdsCreateError("Error in idsRegenerationGetSerialKey.");
    }

    res = dcIdStorageWriteLeaf(0x0050, big_buffer);
    if (res < 0)
    {
        IdsCreateError("Error 0x%08X writing key 0x0050.", res);
    }

    sceKernelDelayThread(700000);
    SetProgress(49, 1);

    memset(big_buffer, 0, 0x200);
    memcpy(big_buffer, macaddress, 6);

    res = dcIdStorageWriteLeaf(0x0044, big_buffer);
    if (res < 0)
    {
        IdsCreateError("Error 0x%08X writing key 0x0044.", res);
    }

    sceKernelDelayThread(700000);
    SetProgress(54, 1);

    if (idsRegenerationGetWlanKey(big_buffer) < 0)
    {
        IdsCreateError("Error in idsRegenerationGetWlanKey.");
    }

    res = dcIdStorageWriteLeaf(0x0045, big_buffer);
    if (res < 0)
    {
        IdsCreateError("Error 0x%08X writing key 0x0045.", res);
    }

    sceKernelDelayThread(700000);
    SetProgress(59, 1);

    if (idsRegenerationGetUsbKeys(big_buffer) < 0)
    {
        IdsCreateError("Error in idsRegenerationGetUsbKeys.");
    }

    for (i = 0; i < 3; i++)
    {
        res = dcIdStorageWriteLeaf(0x0041+i, big_buffer+(0x200*i));
        if (res < 0)
        {
        	IdsCreateError("Error 0x%08X writing key 0x%04X.", res, 0x0041+i);
        }
    }

    sceKernelDelayThread(800000);
    SetProgress(64, 1);

    if (idsRegenerationGetUnkKey140(big_buffer) < 0)
    {
        IdsCreateError("Error in idsRegenerationGetUnkKey140.");
    }

    res = dcIdStorageWriteLeaf(0x0140, big_buffer);
    if (res < 0)
    {
        IdsCreateError("Error 0x%08X writing key 0x0140.", res);
    }

    sceKernelDelayThread(700000);
    SetProgress(69, 1);

    if (idsRegenerationGetMGKey40(big_buffer) < 0)
    {
        IdsCreateError("Error in idsRegenerationGetMGKey40.");
    }

    res = dcIdStorageWriteLeaf(0x0040, big_buffer);
    if (res < 0)
    {
        IdsCreateError("Error 0x%08X writing key 0x0040.", res);
    }

    sceKernelDelayThread(700000);
    SetProgress(74, 1);

    if (idsRegenerationGetUnkKeys3X(big_buffer) < 0)
    {
        IdsCreateError("Error in idsRegenerationGetUnkKeys3X.");
    }

    for (i = 0; i < 0x10; i++)
    {
        res = dcIdStorageWriteLeaf(0x0030+i, big_buffer+(0x200*i));
        if (res < 0)
        {
        	IdsCreateError("Error 0x%08X writing key 0x%04X.", res, 0x0030+i);
        }
    }

    sceKernelDelayThread(800000);
    SetProgress(80, 1);

    res = idsRegenerationGetParentalLockKey(big_buffer);
    if (res > 0)
    {
        res = dcIdStorageWriteLeaf(0x0047, big_buffer);
        if (res < 0)
        {
        	IdsCreateError("Error 0x%08X writing key 0x0047.", res);
        }
    }
    else if (res == 0)
    {
        /* Doesn't apply to this psp */
    }
    else
    {
        IdsCreateError("Error in idsRegenerationGetParentalLockKey.");
    }

    sceKernelDelayThread(800000);
    SetProgress(85, 1);

    res = idsRegenerationGenerateFactoryFirmwareKey(big_buffer);
    if (res > 0)
    {
        res = dcIdStorageWriteLeaf(0x0051, big_buffer);
        if (res < 0)
        {
        	IdsCreateError("Error 0x%08X writing key 0x0051.", res);
        }
    }
    else if (res == 0)
    {
        /* Doesn't apply to this psp */
    }
    else
    {
        IdsCreateError("Error in idsRegenerationGenerateFactoryFirmwareKey.");
    }

    sceKernelDelayThread(800000);
    SetProgress(89, 1);

    res = idsRegenerationGetLCDKey(big_buffer);
    if (res > 0)
    {
        res = dcIdStorageWriteLeaf(0x0008, big_buffer);
        if (res < 0)
        {
        	IdsCreateError("Error 0x%08X writing key 0x0008.", res);
        }
    }
    else if (res == 0)
    {
        /* Doesn't apply to this psp */
    }
    else
    {
        IdsCreateError("Error in idsRegenerationGetLCDKey.");
    }

    sceKernelDelayThread(800000);
    SetProgress(93, 1);

    res = idsRegenerationGenerateCallibrationKey(big_buffer);
    if (res > 0)
    {
        res = dcIdStorageWriteLeaf(0x0007, big_buffer);
        if (res < 0)
        {
        	IdsCreateError("Error 0x%08X writing key 0x0007.", res);
        }
    }
    else if (res == 0)
    {
        /* Doesn't apply to this psp */
    }
    else
    {
        IdsCreateError("Error in idsRegenerationGenerateCallibrationKey.");
    }

    sceKernelDelayThread(800000);
    SetProgress(98, 1);

    res = idsRegenerationGetUnkKeys5253(big_buffer);
    if (res > 0)
    {
        for (i = 0; i < 2; i++)
        {
        	res = dcIdStorageWriteLeaf(0x0052+i, big_buffer+(0x200*i));
        	if (res < 0)
        	{
        		IdsCreateError("Error 0x%08X writing key 0x%04X.", res, 0x0052+i);
        	}
        }
    }
    else if (res == 0)
    {
        /* Doesn't apply to this psp */
    }
    else
    {
        IdsCreateError("Error in idsRegenerationGetUnkKeys5253.");
    }

    res = idsRegenerationGetDefaultXMBColorKey(big_buffer);
    if (res > 0)
    {
        res = dcIdStorageWriteLeaf(0x0054, big_buffer);
        if (res < 0)
        {
        	IdsCreateError("Error 0x%08X writing key 0x0054.", res);
        }
    }
    else if (res == 0)
    {
        /* Doesn't apply to this psp */
    }
    else
    {
        IdsCreateError("Error in idsRegenerationGetDefaultXMBColorKey.");
    }

    // PSP Go: 05g, or a TA-094 by its baryon
    if (kuKernelGetModel() == 4 || IS_06G(baryon))
    {
        CreateGoLeaves();
    }

    res = dcIdStorageFlush();
    if (res < 0)
    {
        IdsCreateError("sceIdStorageFlush failed: 0x%08X.\n", res);
    }

    sceKernelDelayThread(800000);
    SetProgress(100, 1);

    vlfGuiAddEventHandler(0, 1200000, OnCreateIdsComplete, NULL);

    return sceKernelExitDeleteThread(0);
}

int OnBeginCreateIDS(int enter)
{
    if (!enter)
    {
        vlfGuiCancelBottomDialog();
        vlfGuiCancelCentralMenu();
        vlfGuiRemoveText(regiontext);
        regiontext = -1;
        vlfGuiRemoveText(mactext);
        mactext = -1;
        MacPage();
        return VLF_EV_RET_REMOVE_HANDLERS;
    }

    if (enter)
    {
        if (vlfGuiMessageDialog("This operation will delete your current idstorage and create a new one.\n"
        	                    "This process should only be done when a part of the psp is malfunctioning (umd, wlan, etc).\n\n"
        						"Do you want to continue?", VLF_MD_TYPE_NORMAL | VLF_MD_BUTTONS_YESNO | VLF_MD_INITIAL_CURSOR_NO) != VLF_MD_YES)
        {
        	return VLF_EV_RET_NOTHING;
        }
        
        vlfGuiCancelPreviousPageControl();
        vlfGuiCancelCentralMenu();
        vlfGuiRemoveText(regiontext);
        vlfGuiRemoveText(mactext);
        
        ClearProgress();
        status = vlfGuiAddText(80, 100, "Loading modules...");

        progress_bar = vlfGuiAddProgressBar(136);	
        progress_text = vlfGuiAddText(240, 148, "0%");
        vlfGuiSetTextAlignment(progress_text, VLF_ALIGNMENT_CENTER);

        SceUID idscreate_thid = sceKernelCreateThread("idscreate_thread", idscreate_thread, 0x18, 0x10000, 0, NULL);
        if (idscreate_thid >= 0)
        {
        	sceKernelStartThread(idscreate_thid, 0, NULL);
        }	

        return VLF_EV_RET_REMOVE_HANDLERS | VLF_EV_RET_REMOVE_OBJECTS;
    }
    
    return VLF_EV_RET_NOTHING;
}

void PreCreateIdsPage()
{
    char *regions[] =
    {
        "Europe",
        "Japan",
        "America",
        "Korea",
        "United Kingdom",
        "Latin America",
        "Oceania/Australia",
        "China (DVD Region 6)",
        "Russia"
    };

    char *items[] =
    {
        "Create"
    };
    
    if (macrandom)
    {
        u32 md5[4];
        u64 tick;
        SceKernelUtilsMt19937Context ctx;
        
        if (sceRtcGetCurrentTick(&tick) < 0)
        	tick = sceKernelGetSystemTimeWide();

        sceKernelUtilsMd5Digest((u8 *)&tick, sizeof(u64), (u8 *)md5);
        sceKernelUtilsMt19937Init(&ctx, md5[0] ^ md5[1] ^ md5[2] ^ md5[3]);

        macaddress[0] = 0x00;
        
        if (kuKernelGetModel() == 0)
        {
        	macaddress[1] = 0x16;
        	macaddress[2] = 0xFE;
        }
        else
        {
        	macaddress[1] = 0x1D;
        	macaddress[2] = 0xD9;
        }

        macaddress[3] = sceKernelUtilsMt19937UInt(&ctx);
        macaddress[4] = sceKernelUtilsMt19937UInt(&ctx);
        macaddress[5] = sceKernelUtilsMt19937UInt(&ctx);
    }

    regiontext = vlfGuiAddTextF(100, 87, "Region: %s", regions[selectedregion]);
    mactext = vlfGuiAddTextF(100, 110, "MAC address: %02X:%02X:%02X:%02X:%02X:%02X %s", macaddress[0], macaddress[1], macaddress[2], macaddress[3], macaddress[4], macaddress[5], (macrandom) ? "(random)" : "");
    
    vlfGuiCentralMenu(1, items, 0, NULL, 0, 24);
    vlfGuiBottomDialog(VLF_DI_BACK, VLF_DI_ENTER, 1, 0, VLF_DEFAULT, OnBeginCreateIDS);
}

int OnMacErrorSwitch(void *param)
{
    vlfGuiMessageDialog("The WLAN switch is off.", VLF_MD_TYPE_ERROR | VLF_MD_BUTTONS_NONE);    

    return VLF_EV_RET_REMOVE_HANDLERS;
}

int OnMacErrorOther(void *param)
{
    vlfGuiMessageDialog("Cannot get real mac address.", VLF_MD_TYPE_ERROR | VLF_MD_BUTTONS_NONE);

    return VLF_EV_RET_REMOVE_HANDLERS;
}

int OnUpdateMacAddress(void *param)
{
    macrandom = 0;
    vlfGuiSetTextF(mactext, "MAC address: %02X:%02X:%02X:%02X:%02X:%02X", macaddress[0], macaddress[1], macaddress[2], macaddress[3], macaddress[4], macaddress[5]);

    vlfGuiRemoveText(macskip_text);
    vlfGuiRemoveText(mactext);
    macskip_text = -1;
    mactext = -1;
    vlfGuiCancelBottomDialog();
    vlfGuiCancelCentralMenu();
    vlfGuiCancelNextPageControl();
    vlfGuiCancelPreviousPageControl();
    PreCreateIdsPage();

    return VLF_EV_RET_REMOVE_HANDLERS;
}

int getmac_thread(SceSize args, void *argp)
{
    int res, i;
    
    res = dcQueryRealMacAddress(macaddress);
    if (res < 0)
    {
        //switch was off during all DC execution, and has been just turned on
        // Wait some seconds for wlanchipinit thread initialization
        
        vlfGuiAddEventHandler(0, -2, AddWaitIcon, NULL);
        
        for (i = 0; i < 7; i++)
        {
        	vlfGuiDelayAllEvents(1000000);
        	sceKernelDelayThread(1000000);

        	res = dcQueryRealMacAddress(macaddress);

        	if (res >= 0 || (res < 0 && sceWlanGetSwitchState() == 0))
        		break;
        }

        vlfGuiAddEventHandler(0, -2, RemoveWaitIcon, NULL);
        sceKernelDelayThread(100000);

        if (res < 0)
        {
        	if (sceWlanGetSwitchState() == 0)
        	{
        		vlfGuiAddEventHandler(0, -1, OnMacErrorSwitch, NULL);
        	}
        	else
        	{
        		vlfGuiAddEventHandler(0, -1, OnMacErrorOther, NULL);
        	}
        }
    }

    if (res >= 0)
    {
        vlfGuiAddEventHandler(0, -2, OnUpdateMacAddress, NULL);
    }
    
    mac_thid = -1;
    return sceKernelExitDeleteThread(0);
}

int OnGetMac(int enter)
{
    if (enter)
    {
        if (mac_thid >= 0)
        	return VLF_EV_RET_NOTHING;
        
        if (sceWlanGetSwitchState() == 0)
        {
        	vlfGuiMessageDialog("The WLAN switch is off.", VLF_MD_TYPE_ERROR | VLF_MD_BUTTONS_NONE);	
        }
        else
        {
        	mac_thid = sceKernelCreateThread("getmac_thread", getmac_thread, 0x18, 0x10000, 0, NULL);
        	if (mac_thid >= 0)
        	{
        		sceKernelStartThread(mac_thid, 0, NULL);
        	}
        }
    }
    
    return VLF_EV_RET_NOTHING;
}

static int OnMacRightPage(int page)
{
    if (page == 1)
        OnGetMac(1);
    return VLF_EV_RET_NOTHING;
}

int OnMacSelection(int sel)
{
    if (sel == 0)
    {
        OnGetMac(1);
    }
    else
    {
        macrandom = 1;
        vlfGuiRemoveText(macskip_text);
        vlfGuiRemoveText(mactext);
        macskip_text = -1;
        mactext = -1;
        vlfGuiCancelBottomDialog();
        vlfGuiCancelCentralMenu();
        vlfGuiCancelNextPageControl();
        PreCreateIdsPage();
    }
    return VLF_EV_RET_NOTHING;
}

void MacPage()
{
    char *items[] =
    {
        "Get Real MAC",
        "Use Random MAC"
    };

    macskip_text = vlfGuiAddText(240, 80, "Skip this step to generate a random MAC");
    vlfGuiSetTextAlignment(macskip_text, VLF_ALIGNMENT_CENTER);

    if (macrandom)
    {
        mactext = vlfGuiAddText(74, 180, "MAC address: (random)");
    }
    else
    {
        mactext = vlfGuiAddTextF(74, 180, "MAC address: %02X:%02X:%02X:%02X:%02X:%02X", macaddress[0], macaddress[1], macaddress[2], macaddress[3], macaddress[4], macaddress[5]);
    }

    vlfGuiCentralMenu(2, items, 0, OnMacSelection, 0, -8);
    vlfGuiBottomDialog(-1, VLF_DI_ENTER, 1, 0, VLF_DEFAULT, NULL);
    vlfGuiNextPageControl(OnMacRightPage);
}

int OnChangeRegionExitMessage(void *param)
{
    int error = (int)param;

    dcSetCancelMode(0);

    vlfGuiMessageDialog(error_msg, (error) ? VLF_MD_TYPE_ERROR : VLF_MD_TYPE_NORMAL | VLF_MD_BUTTONS_NONE);

    vlfGuiRemoveText(selectreg_text);
    vlfGuiCancelCentralMenu();
    vlfGuiCancelBottomDialog();
    IdStorageMenu(1);
    
    return VLF_EV_RET_REMOVE_HANDLERS;
}

int ChangeRegionExitMessage(int error, char *fmt, ...)
{
    va_list list;
    
    va_start(list, fmt);
    vsprintf(error_msg, fmt, list);
    va_end(list);

    vlfGuiAddEventHandler(0, -1, OnChangeRegionExitMessage, (void *)error);
    
    return sceKernelExitDeleteThread(0);
}

int changereg_thread(SceSize args, void *argp)
{
    u32 tachyon, baryon, pommel, mb, region;
    u64 fuseid;
    int i, res;
    
    if (LoadRegeneration() < 0)
    {
        ChangeRegionExitMessage(1, "Error loading module.");
    }

    dcGetHardwareInfo(&tachyon, &baryon, &pommel, &mb, &fuseid, NULL, NULL);

    if (IS_06G(baryon))
    {
        ChangeRegionExitMessage(1, "Unsupported motherboard.");
    }
    
    region = GetSelectedRegionCode();

    dcSetCancelMode(1);    

    if (idsRegenerationSetup(tachyon, baryon, pommel, mb, fuseid, region, NULL) < 0)
    {
        ChangeRegionExitMessage(1, "Error in idsRegenerationSetup.");
    }

    res = idsRegenerationCreateCertificatesAndUMDKeys(big_buffer);
    if (res < 0)
    {
        ChangeRegionExitMessage(1, "Error 0x%08X creating certificate&umd keys.", res);
    }

    for (i = 0; i < 0x20; i++)
    {
        int res2;
        
        res = dcIdStorageWriteLeaf(0x100+i, big_buffer+(0x200*i));
        res2 = dcIdStorageWriteLeaf(0x120+i, big_buffer+(0x200*i));
        
        if (res == 0x80000025)
        	res = res2;
        else if (res2 == 0x80000025)
        	res2 = res;
        
        if (res < 0 || res2 < 0)
        {
        	ChangeRegionExitMessage(1, "Error 0x%08X writing keys 0x%04X/0x%04X.\n", res, 0x100+i, 0x120+i);
        }
    }

    res = dcIdStorageFlush();
    if (res < 0)
    {
        ChangeRegionExitMessage(1, "sceIdStorageFlush failed: 0x%08X.\n", res);
    }

    res = VerifyCertificates(big_buffer);
    if (res < 0)
    {
        ChangeRegionExitMessage(1, "Certificates verification failed (0x%08X).", res);
    }

    ChangeRegionExitMessage(0, "Region changed succesfully.");
    
    return sceKernelExitDeleteThread(0);
}

int SelectRegionBD(int enter)
{
    if (enter)
    {
        selectedregion = region_page * 5 + vlfGuiCentralMenuSelection();

        if (region_create_flow)
        {
            vlfGuiRemoveText(selectreg_text);
            selectreg_text = -1;
            vlfGuiCancelBottomDialog();
            vlfGuiCancelCentralMenu();
            vlfGuiCancelNextPageControl();
            vlfGuiCancelPreviousPageControl();
            MacPage();
            return VLF_EV_RET_REMOVE_HANDLERS;
        }
        
        if (vlfGuiMessageDialog("After this operation, your current PSN original games will stop working until you download/buy them again, and your PSP will be identified by PS3 and PC as a new device.\n\n"
        						"Do you want to continue?", VLF_MD_TYPE_NORMAL | VLF_MD_BUTTONS_YESNO | VLF_MD_INITIAL_CURSOR_NO) != VLF_MD_YES)
        {
        	return VLF_EV_RET_NOTHING;
        }

        SceUID thid = sceKernelCreateThread("changereg_thread", changereg_thread, 0x18, 0x10000, 0, NULL);
        if (thid >= 0)
        {
        	sceKernelStartThread(thid, 0, NULL);
        }

        return VLF_EV_RET_REMOVE_HANDLERS;
    }
    else
    {
        vlfGuiRemoveText(selectreg_text);
        selectreg_text = -1;
        vlfGuiCancelCentralMenu();
        vlfGuiCancelBottomDialog();

        if (region_page == 1)
        {
            region_page = 0;
            SelectRegionPage(region_create_flow);
            return VLF_EV_RET_NOTHING;
        }

        if (lastids_sel == 0)
        	vlfGuiCancelNextPageControl();

        IdStorageMenu(lastids_sel);
    }

    return VLF_EV_RET_NOTHING;
}

static int OnRegionNextPage(int page)
{
    if (region_page == 0)
    {
        vlfGuiRemoveText(selectreg_text);
        selectreg_text = -1;
        vlfGuiCancelBottomDialog();
        vlfGuiCancelCentralMenu();
        vlfGuiCancelNextPageControl();
        region_page = 1;
        SelectRegionPage(region_create_flow);
    }
    return VLF_EV_RET_NOTHING;
}

static int OnRegionPreviousPage(int page)
{
    if (region_page == 1)
    {
        vlfGuiRemoveText(selectreg_text);
        selectreg_text = -1;
        vlfGuiCancelBottomDialog();
        vlfGuiCancelCentralMenu();
        vlfGuiCancelPreviousPageControl();
        region_page = 0;
        SelectRegionPage(region_create_flow);
    }
    return VLF_EV_RET_NOTHING;
}

void SelectRegionPage(int nextpage)
{
    region_create_flow = nextpage;
    if (region_page != 0 && region_page != 1)
        region_page = 0;
    char *page1[] = {"Europe", "Japan", "America", "Korea", "United Kingdom"};
    char *page2[] = {"Latin America", "Oceania/Australia", "China (DVD 6)", "Russia (DVD 5)"};

    selectreg_text = vlfGuiAddText(240, 60, "Select a region.");
    vlfGuiSetTextAlignment(selectreg_text, VLF_ALIGNMENT_CENTER);

    if (region_page == 0)
    {
        vlfGuiCentralMenu(5, page1, selectedregion < 5 ? selectedregion : 0, NULL, 0, -6);
    }
    else
    {
        vlfGuiCentralMenu(4, page2, selectedregion >= 5 ? selectedregion - 5 : 0, NULL, 0, -6);
    }
    vlfGuiBottomDialog(VLF_DI_BACK, VLF_DI_ENTER, 1, 0, VLF_DEFAULT, SelectRegionBD);

    if (region_page == 0)
    {
        vlfGuiNextPageControl(OnRegionNextPage);
    }
    else
    {
        vlfGuiPreviousPageControl(OnRegionPreviousPage);
    }
}

int OnFixMacExitMessage(void *param)
{
    int error = (int)param;

    vlfGuiMessageDialog(error_msg, (error) ? VLF_MD_TYPE_ERROR : VLF_MD_TYPE_NORMAL | VLF_MD_BUTTONS_NONE);
    return VLF_EV_RET_REMOVE_HANDLERS;
}

void FixMacMessage(int error, char *fmt, ...)
{
    va_list list;
    
    va_start(list, fmt);
    vsprintf(error_msg, fmt, list);
    va_end(list);

    vlfGuiAddEventHandler(0, -1, OnFixMacExitMessage, (void *)error);
}

int fixmac_thread(SceSize args, void *argp)
{
    int res, i;
    u8 macaddress[6];
    
    res = dcQueryRealMacAddress(macaddress);
    if (res < 0)
    {
        //switch was off during all DC execution, and has been just turned on
        // Wait some seconds for wlanchipinit thread initialization
        
        vlfGuiAddEventHandler(0, -2, AddWaitIcon, NULL);
        
        for (i = 0; i < 7; i++)
        {
        	vlfGuiDelayAllEvents(1000000);
        	sceKernelDelayThread(1000000);

        	res = dcQueryRealMacAddress(macaddress);

        	if (res >= 0 || (res < 0 && sceWlanGetSwitchState() == 0))
        		break;
        }

        vlfGuiAddEventHandler(0, -2, RemoveWaitIcon, NULL);
        sceKernelDelayThread(100000);

        if (res < 0)
        {
        	if (sceWlanGetSwitchState() == 0)
        	{
        		vlfGuiAddEventHandler(0, -1, OnMacErrorSwitch, NULL);
        	}
        	else
        	{
        		vlfGuiAddEventHandler(0, -1, OnMacErrorOther, NULL);
        	}
        }
    }

    if (res >= 0)
    {
        memset(big_buffer, 0, 0x200);
        memcpy(big_buffer, macaddress, 6);

        res = dcIdStorageWriteLeaf(0x0044, big_buffer);
        if (res < 0)
        {
        	FixMacMessage(1, "Error 0x%08X writing to idstorage.", res);
        }
        else
        {
        	res = dcIdStorageFlush();
        	
        	if (res >= 0)
        	{
        		FixMacMessage(0, "Original MAC written succesfully.");
        	}
        	else
        	{
        		FixMacMessage(1, "Error 0x%08X in sceIdStorageFlush.", res);
        	}
        }
    }
    
    mac_thid = -1;
    return sceKernelExitDeleteThread(0);
}

void FixMac()
{
    if (mac_thid >= 0)
        return;
    
    if (sceWlanGetSwitchState() == 0)
    {
        vlfGuiMessageDialog("The WLAN switch is off.", VLF_MD_TYPE_ERROR | VLF_MD_BUTTONS_NONE);	
    }
    else
    {
        mac_thid = sceKernelCreateThread("fixmac_thread", fixmac_thread, 0x18, 0x10000, 0, NULL);
        if (mac_thid >= 0)
        {
        	sceKernelStartThread(mac_thid, 0, NULL);
        }
    }    
}

int IdStorageDumpComplete(void *param)
{
    vlfGuiRemoveProgressBar(progress_bar);
    vlfGuiRemoveText(progress_text);
    progress_bar = -1;
    progress_text = -1;

    vlfGuiRemoveText(status);
    status = vlfGuiAddText(240, 100, "IdStorage dump complete.");
    vlfGuiSetTextAlignment(status, VLF_ALIGNMENT_CENTER);

    vlfGuiBottomDialog(VLF_DI_BACK, -1, 1, 0, VLF_DEFAULT, OnBackToNOFromIT);

    return VLF_EV_RET_REMOVE_HANDLERS;
}

int IdStorageRestoreComplete(void *param)
{
    vlfGuiRemoveProgressBar(progress_bar);
    vlfGuiRemoveText(progress_text);
    progress_bar = -1;
    progress_text = -1;

    vlfGuiRemoveText(status);
    status = vlfGuiAddText(240, 100, "IdStorage leaves restored.");
    vlfGuiSetTextAlignment(status, VLF_ALIGNMENT_CENTER);

    vlfGuiBottomDialog(VLF_DI_BACK, -1, 1, 0, VLF_DEFAULT, OnBackToNOFromIT);

    dcSetCancelMode(0);

    return VLF_EV_RET_REMOVE_HANDLERS;
}

int restoreidstorage_thread(SceSize args, void *argp)
{
    SceUID dd, fd;
    SceIoDirent dir;
    u16 leaf;
    u8 buf[0x200];
    char path[256];
    int res, count, size;

    memset(&dir, 0, sizeof(dir));
    dd = sceIoDopen("ms0:/idstorage-dump");
    if (dd < 0)
    {
        IdsCreateError("Cannot open ms0:/idstorage-dump.");
    }

    dcSetCancelMode(1);
    count = 0;

    while (sceIoDread(dd, &dir) > 0)
    {
        if (sscanf(dir.d_name, "0x%hX.bin", &leaf) != 1)
        {
            continue;
        }

        sprintf(path, "ms0:/idstorage-dump/0x%04X.bin", leaf);
        fd = sceIoOpen(path, PSP_O_RDONLY, 0);
        if (fd < 0)
        {
            continue;
        }

        size = sceIoRead(fd, buf, sizeof(buf));
        sceIoClose(fd);
        if (size != sizeof(buf))
        {
            sceIoClose(dd);
            IdsCreateError("Invalid 512-byte leaf file: %s", dir.d_name);
        }

        res = dcIdStorageReadLeaf(leaf, big_buffer);
        if (res < 0)
        {
            res = dcIdStorageCreateLeaf(leaf);
            if (res < 0)
            {
                sceIoClose(dd);
                IdsCreateError("Error 0x%08X creating leaf 0x%04X.", res, leaf);
            }
        }

        res = dcIdStorageWriteLeaf(leaf, buf);
        if (res < 0)
        {
            sceIoClose(dd);
            IdsCreateError("Error 0x%08X restoring leaf 0x%04X.", res, leaf);
        }

        count++;
    }

    sceIoDclose(dd);
    res = dcIdStorageFlush();
    if (res < 0)
    {
        IdsCreateError("sceIdStorageFlush failed: 0x%08X.", res);
    }

    vlfGuiAddEventHandler(0, -1, IdStorageRestoreComplete, NULL);
    return sceKernelExitDeleteThread(0);
}

int OnRestoreIdStorage(int enter)
{
    if (!enter)
    {
        return VLF_EV_RET_NOTHING;
    }

    if (vlfGuiMessageDialog("Restore IdStorage leaves from ms0:/idstorage-dump/?\n\nThis will overwrite existing leaves. Continue?",
        VLF_MD_TYPE_NORMAL | VLF_MD_BUTTONS_YESNO | VLF_MD_INITIAL_CURSOR_NO) != VLF_MD_YES)
    {
        return VLF_EV_RET_NOTHING;
    }

    ClearProgress();
    status = vlfGuiAddText(240, 100, "Restoring IdStorage leaves...");
    vlfGuiSetTextAlignment(status, VLF_ALIGNMENT_CENTER);
    progress_bar = vlfGuiAddProgressBar(136);
    progress_text = vlfGuiAddText(240, 148, "0%");
    vlfGuiSetTextAlignment(progress_text, VLF_ALIGNMENT_CENTER);

    vlfGuiCancelBottomDialog();
    vlfGuiCancelCentralMenu();

    SceUID thid = sceKernelCreateThread("restoreidstorage_thread", restoreidstorage_thread, 0x18, 0x10000, 0, NULL);
    if (thid >= 0)
    {
        sceKernelStartThread(thid, 0, NULL);
    }

    return VLF_EV_RET_REMOVE_HANDLERS | VLF_EV_RET_REMOVE_OBJECTS;
}

int dumpidstorage_thread(SceSize args, void *argp)
{
    u32 tachyon, baryon, pommel, mb;
    u64 fuseid;
    u8 setparam[8];
    u16 leaf;
    int i, j, count, res;
    SceUID fd;
    char path[128];
    char manifest[1024];

    dcGetHardwareInfo(&tachyon, &baryon, &pommel, &mb, &fuseid, NULL, NULL);
    memset(setparam, 0, sizeof(setparam));
    for (i = 0; i < 5; i++)
    {
        if (dcSysconReceiveSetParam(1, setparam) == 0)
        {
            break;
        }
    }

    sceIoMkdir("ms0:/idstorage-dump", 0777);

    // 0x200-0x241 only exist on PSP Go
    static const u16 ranges[][2] = { {0x0004, 0x000F}, {0x0010, 0x0054}, {0x0100, 0x0140}, {0x0200, 0x0241} };

    count = 0;
    for (i = 0; i < sizeof(ranges) / sizeof(ranges[0]); i++)
    {
        for (leaf = ranges[i][0]; leaf <= ranges[i][1]; leaf++)
        {
            res = dcIdStorageReadLeaf(leaf, big_buffer);
            if (res >= 0)
            {
                sprintf(path, "ms0:/idstorage-dump/0x%04X.bin", leaf);
                fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
                if (fd >= 0)
                {
                    sceIoWrite(fd, big_buffer, 0x200);
                    sceIoClose(fd);
                    count++;
                }
            }
        }
    }

    j = sprintf(manifest,
        "tachyon=0x%08lX\nbaryon=0x%08lX\npommel=0x%08lX\nmb=0x%08lX\n",
        (unsigned long)tachyon, (unsigned long)baryon,
        (unsigned long)pommel, (unsigned long)mb);
    j += sprintf(manifest+j,
        "fuseid=0x%08lX%08lX\nmodel=%d\nsetparam=",
        (unsigned long)(u32)(fuseid >> 32),
        (unsigned long)(u32)fuseid,
        kuKernelGetModel());

    for (i = 0; i < 8; i++)
    {
        j += sprintf(manifest+j, "%02X", setparam[i]);
    }
    j += sprintf(manifest+j, "\nleaf_count=%d\n", count);

    fd = sceIoOpen("ms0:/idstorage-dump/manifest.txt", PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd >= 0)
    {
        sceIoWrite(fd, manifest, j);
        sceIoClose(fd);
    }

    vlfGuiAddEventHandler(0, -1, IdStorageDumpComplete, NULL);
    return sceKernelExitDeleteThread(0);
}

int OnDumpIdStorage(int enter)
{
    if (!enter)
    {
        return VLF_EV_RET_NOTHING;
    }

    ClearProgress();
    status = vlfGuiAddText(80, 100, "Dumping IdStorage...");
    progress_bar = vlfGuiAddProgressBar(136);
    progress_text = vlfGuiAddText(240, 148, "");

    vlfGuiCancelBottomDialog();
    vlfGuiCancelCentralMenu();

    SceUID thid = sceKernelCreateThread("dumpidstorage_thread", dumpidstorage_thread, 0x18, 0x10000, 0, NULL);
    if (thid >= 0)
    {
        sceKernelStartThread(thid, 0, NULL);
    }
    else
    {
        vlfGuiAddEventHandler(0, -1, IdStorageDumpComplete, NULL);
    }

    return VLF_EV_RET_REMOVE_HANDLERS | VLF_EV_RET_REMOVE_OBJECTS;
}

int OnIdStorageToolsSelect(int sel)
{
    lastids_sel = sel;
    
    switch (sel)
    {
        case 0:
        	
        	macrandom = 1;
        	selectedregion = 0;
        	region_page = 0;
        	vlfGuiCancelCentralMenu();
        	vlfGuiCancelBottomDialog();
        	SelectRegionPage(1);
        	
        	return VLF_EV_RET_NOTHING;
        break;

        case 1:
        	
        	selectedregion = 0;
        	region_page = 0;
        	vlfGuiCancelCentralMenu();
        	vlfGuiCancelBottomDialog();
        	SelectRegionPage(0);
        	
        	return VLF_EV_RET_NOTHING;
        break;

        case 2:

        	FixMac();
        	return VLF_EV_RET_NOTHING;

        break;

        case 3:

            if (vlfGuiMessageDialog("This will read IdStorage and write 512-byte leaf dumps to ms0:/idstorage-dump/. It does not modify IdStorage.\n\nContinue?",
                VLF_MD_TYPE_NORMAL | VLF_MD_BUTTONS_YESNO | VLF_MD_INITIAL_CURSOR_NO) == VLF_MD_YES)
            {
                OnDumpIdStorage(1);
            }
            return VLF_EV_RET_NOTHING;

        break;

        case 4:

            OnRestoreIdStorage(1);
            return VLF_EV_RET_NOTHING;

        break;

    }    
    
    return VLF_EV_RET_REMOVE_OBJECTS | VLF_EV_RET_REMOVE_HANDLERS;
}

int OnBackToNOFromIT(int enter)
{
    if (!enter)
    {
        if (status >= 0)
        {
            vlfGuiRemoveText(status);
            status = -1;
        }
        vlfGuiCancelCentralMenu();
        vlfGuiCancelBottomDialog();
        NandOperationsMenu(3);		
    }

    return VLF_EV_RET_NOTHING;
}

void IdStorageMenu(int sel)
{
    char *items[] =
    {
        "Create New IdStorage",
        "Change region",
        "Fix MAC address",
        "Dump IdStorage",
        "Restore IdStorage"
    };

    vlfGuiCentralMenu(5, items, sel, OnIdStorageToolsSelect, 0, -6);
    vlfGuiBottomDialog(VLF_DI_BACK, VLF_DI_ENTER, 1, 0, VLF_DEFAULT, OnBackToNOFromIT);
}

