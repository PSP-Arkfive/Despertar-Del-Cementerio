// Host build of idStorageRegen that replays DC10's idscreate_thread() leaf writes.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <openssl/sha.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef unsigned SceSize;
typedef int SceUID;
typedef SHA_CTX SceKernelUtilsSha1Context;

#define pspSdkSetK1(k1) (k1)
#define sceKernelExitDeleteThread(status) (status)
#define sceKernelExtendKernelStack(size, func, arg) (((int (*)(void *))(func))(arg))
// DC10 formats IdStorage first, so lookups during generation see empty leaves
#define sceIdStorageLookup(key, offset, buf, len) memset(buf, 0, len)
#define sceKernelUtilsSha1BlockInit(ctx) SHA1_Init(ctx)
#define sceKernelUtilsSha1BlockUpdate(ctx, data, len) SHA1_Update(ctx, data, len)
#define sceKernelUtilsSha1BlockResult(ctx, out) SHA1_Final(out, ctx)
#define sceKernelUtilsSha1Digest(data, len, out) SHA1(data, len, out)
// Only used by the threaded PSP entry point, which the host does not call
#define sceKernelCreateThread(...) (-1)
#define sceKernelStartThread(...) (-1)
#define sceKernelWaitThreadEnd(...) (0)
#define sceKernelDcacheWritebackAll()
#define sceKernelIcacheInvalidateAll()

#include "idsregeneration.c"

#define LEAVES 0x200

static u8 leaves[LEAVES][0x200];
static u8 indexed[LEAVES];
static u8 big_buffer[0x4000];

static void write_leaf(int leaf, const u8 *data)
{
    if (!indexed[leaf])
    {
        fprintf(stderr, "Leaf 0x%04X is written but missing from the index\n", leaf);
        exit(1);
    }
    memcpy(leaves[leaf], data, 0x200);
}

static void write_leaves(int first, int count)
{
    for (int i = 0; i < count; i++)
        write_leaf(first + i, big_buffer + 0x200 * i);
}

static void parse_bytes(const char *hex, u8 *out, int count)
{
    for (int i = 0; i < count; i++)
    {
        unsigned value = 0;
        sscanf(hex + i * 2, "%2x", &value);
        out[i] = value;
    }
}

// A Fuse ID belongs to a dump only if all six certificate CMACs in leaves 0x100-0x102 match
static int check_fuseid(u64 fuseid, const char *path)
{
    static u8 buf[0x600];
    SomeStructure ss;
    u32 c[0x40 / 4];
    u8 mac[16];
    AES_KEY ctx;
    int b = 0;

    FILE *file = fopen(path, "rb");
    if (!file || fread(buf, 1, sizeof(buf), file) != sizeof(buf))
        return 1;
    fclose(file);

    g_fuseid = fuseid;
    CreateSS(&ss);
    GenerateSigncheck(&ss, &b, (void *)c);
    AES_set_encrypt_key((void *)(c + 8), 128, &ctx);
    for (int i = 0; i < 3; i++)
        AES_encrypt((u8 *)c, (u8 *)c, &ctx);

    for (int i = 0; i < 6; i++)
    {
        EncryptRegion((void *)c, buf + 0x38 + i * 0xB8, 0xA8, mac);
        if (memcmp(mac, buf + 0xE0 + i * 0xB8, 16))
            return 2;
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 4 && !strcmp(argv[1], "--check"))
        return check_fuseid(strtoull(argv[2], NULL, 16), argv[3]);

    static const struct { const char *name; int mb; } boards[] = {
        {"TA-079v1", TA_079v1}, {"TA-079v2", TA_079v2}, {"TA-079v3", TA_079v3},
        {"TA-079v4", TA_079v4}, {"TA-079v5", TA_079v5}, {"TA-081v1", TA_081v1},
        {"TA-081v2", TA_081v2}, {"TA-082", TA_082}, {"TA-086", TA_086},
        {"TA-085v1", TA_085v1}, {"TA-085v2", TA_085v2},
        {"TA-088v1", TA_088v1_TA_088v2}, {"TA-088v2", TA_088v1_TA_088v2},
        {"TA-088v3", TA_088v3}, {"TA-090v1", TA_090v1}, {"TA-090v2", TA_090v2},
        {"TA-090v3", TA_090v3}, {"TA-091", TA_091}, {"TA-092", TA_092},
        {"TA-093v1", TA_093v1}, {"TA-093v2", TA_093v2}, {"TA-094", TA_094},
        {"TA-095v1", TA_095v1}, {"TA-095v2", TA_095v2}, {"TA-095v3", TA_095v3},
        {"TA-095v4", TA_095v4}, {"TA-096", TA_096_TA_097}, {"TA-097", TA_096_TA_097},
    };

    if (argc != 7)
    {
        fprintf(stderr, "Usage: %s BOARD REGION FUSEID SETPARAM MAC OUTPUT_DIR\n", argv[0]);
        return 1;
    }

    int mb = -1;
    for (size_t i = 0; i < sizeof(boards) / sizeof(boards[0]); i++)
        if (!strcmp(argv[1], boards[i].name))
            mb = boards[i].mb;
    if (mb < 0)
    {
        fprintf(stderr, "Unknown board: %s\n", argv[1]);
        return 1;
    }

    u8 setparam[8], mac[6];
    parse_bytes(argv[4], setparam, 8);
    parse_bytes(argv[5], mac, 6);

    idsRegenerationSetup(0, 0, 0, mb, strtoull(argv[3], NULL, 16), atoi(argv[2]), setparam);

    IdsIndex index[32];
    int n = 0;
    if (idsRegenerationGetIndex(index, &n) < 0)
    {
        fprintf(stderr, "idStorageRegen has no leaf index for %s\n", argv[1]);
        return 1;
    }
    for (int i = 0; i < n; i++)
        for (int leaf = index[i].keyfirst; leaf <= index[i].keyend; leaf++)
            indexed[leaf] = 1;

    g_buf = big_buffer;
    generate_thread(0, NULL);
    if (g_result < 0)
    {
        fprintf(stderr, "Certificate and UMD key generation failed: %d\n", g_result);
        return 1;
    }
    for (int i = 0; i < 0x20; i++)
    {
        write_leaf(0x100 + i, big_buffer + 0x200 * i);
        write_leaf(0x120 + i, big_buffer + 0x200 * i);
    }

    idsRegenerationGetHwConfigKeys(big_buffer);
    write_leaves(0x04, 3);
    idsRegenerationGetMGKeys(big_buffer);
    write_leaves(0x10, 0x20);
    idsRegenerationGetFactoryBadBlocksKey(big_buffer);
    write_leaves(0x0F, 1);
    idsRegenerationGetSerialKey(big_buffer);
    write_leaves(0x50, 1);
    memset(big_buffer, 0, 0x200);
    memcpy(big_buffer, mac, sizeof(mac));
    write_leaves(0x44, 1);
    idsRegenerationGetWlanKey(big_buffer);
    write_leaves(0x45, 1);
    idsRegenerationGetUsbKeys(big_buffer);
    write_leaves(0x41, 3);
    idsRegenerationGetUnkKey140(big_buffer);
    write_leaves(0x140, 1);
    idsRegenerationGetMGKey40(big_buffer);
    write_leaves(0x40, 1);
    idsRegenerationGetUnkKeys3X(big_buffer);
    write_leaves(0x30, 0x10);
    if (idsRegenerationGetParentalLockKey(big_buffer) > 0)
        write_leaves(0x47, 1);
    if (idsRegenerationGenerateFactoryFirmwareKey(big_buffer) > 0)
        write_leaves(0x51, 1);
    if (idsRegenerationGetLCDKey(big_buffer) > 0)
        write_leaves(0x08, 1);
    if (idsRegenerationGenerateCallibrationKey(big_buffer) > 0)
        write_leaves(0x07, 1);
    if (idsRegenerationGetUnkKeys5253(big_buffer) > 0)
        write_leaves(0x52, 2);
    if (idsRegenerationGetDefaultXMBColorKey(big_buffer) > 0)
        write_leaves(0x54, 1);

    for (int leaf = 0; leaf < LEAVES; leaf++)
    {
        if (!indexed[leaf])
            continue;
        char path[512];
        snprintf(path, sizeof(path), "%s/0x%04X.bin", argv[6], leaf);
        FILE *file = fopen(path, "wb");
        if (!file || fwrite(leaves[leaf], 1, 0x200, file) != 0x200 || fclose(file))
        {
            fprintf(stderr, "Cannot write %s\n", path);
            return 1;
        }
    }
    return 0;
}
