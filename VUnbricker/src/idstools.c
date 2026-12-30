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
        case 7: return 10; // China/Hong Kong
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
        "China/Hong Kong",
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
    char *page2[] = {"Latin America", "Oceania/Australia", "China/Hong Kong", "Russia"};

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

    count = 0;
    for (leaf = 0x0004; leaf <= 0x000F; leaf++)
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

    for (leaf = 0x0010; leaf <= 0x0054; leaf++)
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

    for (leaf = 0x0100; leaf <= 0x0140; leaf++)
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

