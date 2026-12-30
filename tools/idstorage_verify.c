#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aes.h"

typedef unsigned char u8;
typedef uint32_t u32;

typedef struct {
    u8 buf1[8];
    u8 buf2[8];
    u8 buf3[8];
} SomeStructure;

typedef struct {
    int t;
    int m;
} UmdIndex;

typedef struct {
    u32 t;
    u32 m;
    u8 key[16];
} UmdKey;

typedef struct {
    int unk1;
    u8 buf1[16];
    u8 buf2[16];
    UmdIndex outbuf[1024];
} Param3;

static u8 idskey0[16] = {
    0x47, 0x5E, 0x09, 0xF4, 0xA2, 0x37, 0xDA, 0x9B,
    0xEF, 0xFF, 0x3B, 0xC0, 0x77, 0x14, 0x3D, 0x8A
};

static void P1(u8 *buf) {
    u8 m[64];
    u8 rr[5] = {1, 15, 54, 120, 64};
    memset(m, 0, sizeof(m));
    memcpy(m, buf, 60);
    for (int i = 0; i < 60; i++) {
        u8 ss[5];
        for (int j = 0; j < 5; j++) {
            u8 x = 0;
            u32 y = m[i];
            u8 c = rr[j];
            while (c) {
                if (c & 1) x ^= (u8)y;
                y <<= 1;
                if (y & 0x100) y ^= 0x11D;
                c >>= 1;
            }
            ss[j] = x;
        }
        for (int j = 0; j < 5; j++) m[i + j] ^= ss[j];
    }
    memcpy(buf + 60, m + 60, 4);
}

static void GenerateSigncheck(SomeStructure *ss, int *b, u8 *out) {
    AES_KEY ctx, ctx2;
    u8 k1[16], k2[16];
    AES_set_encrypt_key(idskey0, 128, &ctx);
    AES_set_decrypt_key(idskey0, 128, &ctx2);
    for (int i = 0; i < 16; i++) k1[i] = k2[i] = ss->buf1[i % 8];
    for (int i = 0; i < 3; i++) {
        AES_encrypt(k2, k2, &ctx);
        AES_decrypt(k1, k1, &ctx2);
    }
    AES_set_encrypt_key(k2, 128, &ctx);
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) AES_encrypt(k1, k1, &ctx);
        memcpy(out + i * 16, k1, 16);
    }
    memcpy(out + 48, ss->buf1, 8);
    memcpy(out + 56, b, 4);
    P1(out);
}

static int EncryptRegion(u8 *scheck, u8 *in, u32 size, u8 *out) {
    u32 v = size / 16;
    int a = size & 15;
    u8 k1[16], k2[16], *r;

    if (a != 0) {
        v++;
        r = k1;
        int i;
        for (i = 0; i < a; i++) k1[i] = in[size - a + i];
        k1[i++] = 0x80;
        while (i < 16) k1[i++] = 0;
        a = 16;
    } else {
        r = in + v * 16 - 16;
    }

    AES_KEY ctx;
    AES_set_encrypt_key(scheck, 128, &ctx);
    memset(out, 0, 16);
    for (u32 i = 0; i < v - 1; i++) {
        for (int j = 0; j < 16; j++) out[j] ^= in[i * 16 + j];
        AES_encrypt(out, out, &ctx);
    }
    for (int i = 0; i < 16; i++) out[i] ^= r[i];

    memset(k2, 0, 16);
    AES_encrypt(k2, k2, &ctx);
    a = a ? 2 : 1;
    for (int z = 0; z < a; z++) {
        u32 x = (signed char)k2[0] < 0;
        for (int j = 0; j < 15; j++) k2[j] = (k2[j + 1] >> 7) | (k2[j] << 1);
        k2[15] <<= 1;
        if (x) k2[15] ^= 0x87;
    }
    for (int i = 0; i < 16; i++) out[i] ^= k2[i];
    AES_encrypt(out, out, &ctx);
    return 0;
}

static int sub_e38(u32 a0, u32 a1, u32 a2, u32 a3) {
    if (a1 < a3) return 0;
    if (a3 < a1) return 2;
    if (a0 < a2) return 0;
    if (a2 >= a0) return 1;
    return 2;
}

static UmdKey *FindKey(UmdKey *keys, int count, u32 t, u32 m) {
    u8 *key = NULL;
    int x;
    static u8 k1708[16] = {0x05,0x8F,0xE5,0x35,0xA0,0x4C,0x89,0xB1,0xC0,0x12,0xAD,0xE7,0xDA,0x06,0xD9,0x22};
    static u8 k16D0[16] = {0x80,0x8C,0x8D,0xA8,0x66,0x65,0x5C,0x11,0x35,0x12,0xA6,0xBF,0x96,0x6D,0x3C,0x46};
    static u8 k1698[16] = {0x77,0xA5,0x97,0xDE,0x0A,0xF3,0xEF,0x40,0x06,0x96,0x00,0x9C,0x03,0x3C,0xE3,0xAE};
    static u8 k1664[16] = {0x9F,0x26,0xB3,0x3D,0x66,0xAF,0xFC,0xF7,0xC6,0xC0,0x1A,0x35,0xAB,0x32,0x24,0x22};
    static u8 k1614[16] = {0xAA,0x62,0x42,0x04,0x9E,0x40,0xFB,0xBF,0x91,0x16,0xC3,0x23,0x6F,0xEA,0x17,0xEF};
    static u8 k1598[16] = {0x1A,0x4A,0xA0,0x55,0x30,0x8D,0x2B,0xBC,0x63,0x2B,0x54,0x68,0xBB,0x3A,0x9D,0x5B};
    static u8 k1564[16] = {0xF2,0x2C,0x77,0xAA,0x4B,0x1C,0x14,0x01,0x9D,0xE5,0x53,0x23,0xE3,0x41,0x3D,0x21};
    static u8 k14D0[16] = {0x42,0x01,0x82,0x19,0x24,0xFF,0x0C,0x34,0xEB,0xB4,0x3F,0x5D,0xCA,0x80,0x7E,0x8D};
    static u8 k1498[16] = {0x40,0x78,0x66,0xEB,0x9B,0xA5,0xE9,0x29,0x0B,0x2F,0x8E,0x4D,0x30,0x11,0x67,0x54};
    static u8 k1460[16] = {0x27,0xC7,0x59,0xF1,0x48,0xD8,0x7E,0xA8,0xC0,0xC2,0x7F,0x01,0x3A,0xE6,0xEC,0xD6};
    static u8 k13F0[16] = {0x3A,0xBA,0x2E,0x14,0xC1,0x07,0x37,0x9F,0x5F,0x03,0x3F,0x79,0x4D,0xE0,0xCE,0x7E};
    static u8 k13BC[16] = {0x71,0x16,0x41,0x21,0xC3,0xE0,0x6A,0xB5,0x76,0x57,0x35,0x90,0xAB,0x22,0x3E,0xFD};
    static UmdKey result;

    if (sub_e38(t, m, 0x1000004F, 0x80000000) == 1) key = k1708;
    else if (sub_e38(t, m, 0x1000004F, 0x80000000) >= 2) {
        x = sub_e38(t, m, 0x3000001F, 0x80000000);
        if (x == 1) key = k16D0;
        else if (x >= 2) {
            x = sub_e38(t, m, 0x3000003F, 0x80000000);
            if (x == 1) key = k1698;
            else if (x >= 2) key = sub_e38(t, m, 0x3000004F, 0x80000000) == 1 ? k1664 : NULL;
            else key = sub_e38(t, m, 0x3000002F, 0x80000000) == 1 ? k1614 : NULL;
        } else {
            if (sub_e38(t, m, 0x2000000F, 0x80000000) == 1) key = k1598;
            else if (sub_e38(t, m, 0x3000000F, 0x80000000) == 1) key = k1564;
        }
    } else {
        x = sub_e38(t, m, 0x1000001F, 0x80000000);
        if (x == 1) key = k14D0;
        else if (x >= 2) {
            x = sub_e38(t, m, 0x1000002F, 0x80000000);
            if (x == 1) key = k1498;
            else if (sub_e38(t, m, 0x1000003F, 0x80000000) == 1) key = k1460;
        } else {
            if (sub_e38(t, m, 1, 0x70000000) == 1) key = k13F0;
            else if (sub_e38(t, m, 0x1000000F, 0x80000000) == 1) key = k13BC;
        }
    }

    if (!key) {
        for (int i = 0; i < count; i++) {
            if (keys[i].t == t && keys[i].m == m) {
                memcpy(result.key, keys[i].key, 16);
                result.t = t;
                result.m = m;
                return &result;
            }
        }
        return NULL;
    }

    result.t = t;
    result.m = m;
    memcpy(result.key, key, 16);
    return &result;
}

static void CreateSS(SomeStructure *ss, uint64_t fuse) {
    u32 low = (u32)fuse;
    u32 high = (u32)(fuse >> 32);
    u8 buf3[8];
    memcpy(buf3, &high, 4);
    memcpy(buf3 + 4, &low, 4);
    memset(ss, 0, sizeof(*ss));
    memcpy(ss->buf3, buf3, 8);
    for (int i = 0; i < 4; i++) {
        ss->buf1[3 - i] = buf3[i];
        ss->buf1[7 - i] = buf3[4 + i];
    }
}

static int UM2(SomeStructure *ss, u8 *predata, u8 *out, UmdIndex *mi, u32 n,
                UmdKey *keys, int key_count) {
    u8 seed[16] = {
        0x9F, 0x46, 0xF9, 0xFC, 0xFA, 0xB2, 0xAD, 0x05,
        0x69, 0xF6, 0x88, 0xD8, 0x79, 0x4B, 0x92, 0xBA
    };
    Param3 *p = (Param3 *)(out + 0x48C);
    AES_KEY ctx1, ctx2;
    AES_set_encrypt_key(seed, 128, &ctx1);
    AES_set_decrypt_key(seed, 128, &ctx2);
    memcpy(p->buf1, predata, 12);
    memset(p->buf1 + 12, 0, 4);
    memcpy(p->buf2, p->buf1, 16);
    for (int i = 0; i < 11; i++) {
        AES_encrypt(p->buf1, p->buf1, &ctx1);
        AES_decrypt(p->buf2, p->buf2, &ctx2);
    }

    p->outbuf[0].t = -1;
    p->outbuf[0].m = 0x80000001;
    int idx_cnt = (((n + 20) / 20) * 4 + ((n + 20) / 20)) * 4;
    p->unk1 = (((idx_cnt / 5) * 2) + (idx_cnt / 5)) * 2;
    u8 *idx_end = (u8 *)&p->outbuf[idx_cnt];
    u8 *key_end = idx_end + idx_cnt * 16;
    memset(idx_end, 0, 16);

    for (int i = 0; i < n; i++) {
        p->outbuf[i + 1].t = mi[i].t;
        p->outbuf[i + 1].m = mi[i].m;
        UmdKey *k = FindKey(keys, key_count, mi[i].t, mi[i].m);
        if (!k) return -2;
        memcpy(idx_end + 16 + i * 16, k->key, 16);
    }
    int i = n;
    i++;
    for (int j = i; j < idx_cnt; j++) {
        p->outbuf[j].t = mi[0].t;
        p->outbuf[j].m = mi[0].m;
        UmdKey *k = FindKey(keys, key_count, mi[0].t, mi[0].m);
        if (!k) return -3;
        memcpy(idx_end + j * 16, k->key, 16);
    }

    AES_set_encrypt_key(p->buf1, 128, &ctx1);
    for (int z = 1; z < idx_cnt; z++) AES_encrypt(idx_end + 16 * z, idx_end + 16 * z, &ctx1);
    EncryptRegion(p->buf2, (u8 *)p->outbuf, idx_cnt * 24, key_end);

    int unk[4] = {0};
    u8 tmp[64];
    GenerateSigncheck(ss, unk, tmp);
    AES_set_encrypt_key(tmp + 32, 128, &ctx1);
    for (int z = 0; z < 3; z++) AES_encrypt(tmp + 16, tmp + 16, &ctx1);
    AES_set_encrypt_key(tmp + 16, 128, &ctx1);
    AES_encrypt(p->buf1, p->buf1, &ctx1);
    for (int z = 0; z < 16; z++) p->buf2[z] ^= p->buf1[z];
    AES_encrypt(p->buf2, p->buf2, &ctx1);
    return idx_cnt * 24 + 52;
}

static int GenKeys(SomeStructure *ss, u8 *predata, u8 *out, UmdIndex *mi, int n,
                    UmdKey *keys, int key_count) {
    int b = 0;
    u32 c[16];
    memset(out, 0, 0x4000);
    memcpy(out, predata + 16, 0x478);
    GenerateSigncheck(ss, &b, (u8 *)c);

    AES_KEY ctx, ctx2;
    AES_set_encrypt_key((u8 *)(c + 8), 128, &ctx);
    for (int i = 0; i < 2; i++) AES_encrypt((u8 *)(c + 4), (u8 *)(c + 4), &ctx);
    for (int i = 0; i < 3; i++) AES_encrypt((u8 *)c, (u8 *)c, &ctx);

    u8 *buf = out;
    for (int block = 0; block < 6; block++) {
        AES_set_decrypt_key((u8 *)"FlashROM PreCalc", 128, &ctx2);
        AES_set_encrypt_key((u8 *)(c + 4), 128, &ctx);
        for (int j = 0; j < 32; j += 16) {
            AES_decrypt(buf + 0xC0 + j, buf + 0xC0 + j, &ctx2);
            if (j > 0) {
                for (int k = 0; k < 16; k++) buf[0xC0 + j + k] ^= buf[0xB0 + j + k];
            }
            AES_encrypt(buf + 0xC0 + j, buf + 0xC0 + j, &ctx);
        }
        EncryptRegion((u8 *)c, buf + 0x38, 0xA8, buf + 0xE0);
        buf += 0xB8;
    }
    return UM2(ss, predata, out, mi, n, keys, key_count);
}

static int inverse_genkey_pairs(SomeStructure *ss, u8 *predata, u8 *live, u8 *candidate, int um2_alt_offsets, int um2_hc095_offsets) {
    u32 c[16];
    int b = 0;
    GenerateSigncheck(ss, &b, (u8 *)c);

    AES_KEY ctx, ctx2;
    AES_set_encrypt_key((u8 *)(c + 8), 128, &ctx);
    for (int i = 0; i < 2; i++) AES_encrypt((u8 *)(c + 4), (u8 *)(c + 4), &ctx);
    for (int i = 0; i < 3; i++) AES_encrypt((u8 *)c, (u8 *)c, &ctx);

    AES_set_encrypt_key((u8 *)"FlashROM PreCalc", 128, &ctx2);
    memcpy(candidate, predata, 1160);

    u8 signcheck[64];
    GenerateSigncheck(ss, &b, signcheck);
    u8 header_key[16];
    memcpy(header_key, signcheck + 16, 16);
    AES_KEY header_ctx;
    AES_set_encrypt_key(signcheck + 32, 128, &header_ctx);
    for (int i = 0; i < 3; i++) {
        AES_encrypt(header_key, header_key, &header_ctx);
    }

    u8 pbuf1[16], pbuf2[16];
    u32 pbuf1_off = um2_hc095_offsets ? 0x8C : (um2_alt_offsets ? 0x8C : 0x90);
    u32 pbuf2_off = um2_hc095_offsets ? 0x9C : (um2_alt_offsets ? 0x9C : 0xA0);
    memcpy(pbuf1, live + 2 * 512 + pbuf1_off, 16);
    memcpy(pbuf2, live + 2 * 512 + pbuf2_off, 16);
    AES_set_decrypt_key(header_key, 128, &header_ctx);
    AES_decrypt(pbuf1, pbuf1, &header_ctx);
    AES_decrypt(pbuf2, pbuf2, &header_ctx);
    for (int i = 0; i < 16; i++) pbuf2[i] ^= pbuf1[i];

    u8 seed_key[16] = {
        0x9F, 0x46, 0xF9, 0xFC, 0xFA, 0xB2, 0xAD, 0x05,
        0x69, 0xF6, 0x88, 0xD8, 0x79, 0x4B, 0x92, 0xBA
    };
    AES_set_decrypt_key(seed_key, 128, &header_ctx);
    for (int i = 0; i < 11; i++) AES_decrypt(pbuf1, pbuf1, &header_ctx);
    AES_set_encrypt_key(seed_key, 128, &header_ctx);
    for (int i = 0; i < 11; i++) AES_encrypt(pbuf2, pbuf2, &header_ctx);
    memcpy(candidate, pbuf1, 12);
    memcpy(candidate + 16, live, 0x478);
    memcpy(candidate + 16, live, 0x478);

    for (int block = 0; block < 6; block++) {
        int source_base = block * 184;
        int live_base = block * 184;
        u8 live0[16], live16[16];
        memcpy(live0, live + live_base + 0xC0, 16);
        memcpy(live16, live + live_base + 0xD0, 16);

        u8 dec0[16];
        AES_set_decrypt_key((u8 *)(c + 4), 128, &ctx);
        AES_decrypt(live0, dec0, &ctx);
        u8 source0[16];
        AES_set_encrypt_key((u8 *)"FlashROM PreCalc", 128, &ctx2);
        AES_encrypt(dec0, source0, &ctx2);

        u8 dec16[16];
        AES_decrypt(live16, dec16, &ctx);
        for (int i = 0; i < 16; i++) dec16[i] ^= live0[i];
        u8 source16[16];
        AES_encrypt(dec16, source16, &ctx2);

        memcpy(candidate + 16 + source_base + 0xC0, source0, 16);
        memcpy(candidate + 16 + source_base + 0xD0, source16, 16);
    }
    return 0;
}

static uint64_t parse_hex(const char *text) {
    return strtoull(text, NULL, 16);
}

static int read_live_leaf(const char *live_dir, u32 leaf, u8 out[512]) {
    char path[512];
    FILE *file;

    snprintf(path, sizeof(path), "%s/0x%04X.bin", live_dir, leaf);
    file = fopen(path, "rb");
    if (!file) {
        snprintf(path, sizeof(path), "%s/keys/0x%04X.bin", live_dir, leaf);
        file = fopen(path, "rb");
    }
    if (!file) return -1;
    fread(out, 1, 512, file);
    fclose(file);
    return 0;
}

static int read_file(const char *path, u8 **data, size_t *size) {
    FILE *file = fopen(path, "rb");
    if (!file) return -1;
    fseek(file, 0, SEEK_END);
    long length = ftell(file);
    rewind(file);
    u8 *buffer = malloc(length > 0 ? (size_t)length : 1);
    if (!buffer) {
        fclose(file);
        return -1;
    }
    fread(buffer, 1, (size_t)length, file);
    fclose(file);
    *data = buffer;
    *size = (size_t)length;
    return 0;
}

int main(int argc, char **argv) {
    const char *predata_path = NULL;
    const char *mi_path = NULL;
    const char *umdkeys_path = NULL;
    const char *live_dir = NULL;
    const char *generated_path = NULL;
    uint64_t fuse = 0;
    uint64_t brute_low48 = 0;
    int do_brute_low48 = 0;
    int do_mutation_one_bit = 0;
    int do_brute_mi_entry = 0;
    int do_brute_mi_entry_fixed = 0;
    int do_brute_mi_entry_fixed_five = 0;
    int do_brute_mi_entry_fixed_many = 0;
    int do_descent_mi = 0;
    int do_coordinate_descent_mi = 0;
    int do_beam_mi = 0;
    int do_brute_hc095_seed = 0;
    int do_brute_hc095_keybase = 0;
    int do_inverse_live = 0;
    int um2_alt_offsets = 0;
    int um2_hc095_offsets = 0;
    int do_pack_live = 0;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--predata") && i + 1 < argc) predata_path = argv[++i];
        else if (!strcmp(argv[i], "--mi") && i + 1 < argc) mi_path = argv[++i];
        else if (!strcmp(argv[i], "--umdkeys") && i + 1 < argc) umdkeys_path = argv[++i];
        else if (!strcmp(argv[i], "--live-dir") && i + 1 < argc) live_dir = argv[++i];
        else if (!strcmp(argv[i], "--generated") && i + 1 < argc) generated_path = argv[++i];
        else if (!strcmp(argv[i], "--fuseid") && i + 1 < argc) fuse = parse_hex(argv[++i]);
        else if (!strcmp(argv[i], "--brute-low48") && i + 1 < argc) {
            brute_low48 = parse_hex(argv[++i]);
            do_brute_low48 = 1;
        }
        else if (!strcmp(argv[i], "--mutation-one-bit")) {
            do_mutation_one_bit = 1;
        }
        else if (!strcmp(argv[i], "--brute-mi-entry")) {
            do_brute_mi_entry = 1;
        }
        else if (!strcmp(argv[i], "--brute-mi-entry-fixed")) {
            do_brute_mi_entry_fixed = 1;
        }
        else if (!strcmp(argv[i], "--brute-mi-entry-fixed-five")) {
            do_brute_mi_entry_fixed_five = 1;
        }
        else if (!strcmp(argv[i], "--brute-mi-entry-fixed-many")) {
            do_brute_mi_entry_fixed_many = 1;
        }
        else if (!strcmp(argv[i], "--descent-mi")) {
            do_descent_mi = 1;
        }
        else if (!strcmp(argv[i], "--coordinate-descent-mi")) {
            do_coordinate_descent_mi = 1;
        }
        else if (!strcmp(argv[i], "--beam-mi")) {
            do_beam_mi = 1;
        }
        else if (!strcmp(argv[i], "--brute-hc095-seed")) {
            do_brute_hc095_seed = 1;
        }
        else if (!strcmp(argv[i], "--brute-hc095-keybase")) {
            do_brute_hc095_keybase = 1;
        }
        else if (!strcmp(argv[i], "--inverse-live")) {
            do_inverse_live = 1;
        }
        else if (!strcmp(argv[i], "--um2-alt-offsets")) {
            um2_alt_offsets = 1;
        }
        else if (!strcmp(argv[i], "--um2-hc095-offsets")) {
            um2_hc095_offsets = 1;
        }
        else if (!strcmp(argv[i], "--pack-live")) {
            do_pack_live = 1;
        }
    }

    if (!predata_path || !mi_path || !umdkeys_path || !generated_path) {
        fprintf(stderr, "Usage: %s --predata FILE --mi FILE --umdkeys FILE --fuseid HEX --generated FILE [--live-dir DIR] [--pack-live]\n", argv[0]);
        return 1;
    }

    u8 *predata, *mi_data, *umdkey_data;
    size_t predata_size, mi_size, umdkey_size;
    if (read_file(predata_path, &predata, &predata_size) ||
        read_file(mi_path, &mi_data, &mi_size) ||
        read_file(umdkeys_path, &umdkey_data, &umdkey_size)) {
        fprintf(stderr, "Failed to read input files\n");
        return 1;
    }

    UmdIndex mi[77];
    UmdKey *keys = (UmdKey *)umdkey_data;
    int key_count = (int)(umdkey_size / 24);
    if (predata_size != 1160 || mi_size != 616) {
        fprintf(stderr, "Invalid predata/MI sizes\n");
        return 1;
    }
    for (int i = 0; i < 77; i++) {
        mi[i].t = *(int *)(mi_data + i * 8);
        mi[i].m = *(int *)(mi_data + i * 8 + 4);
    }

    if (do_pack_live) {
        if (!live_dir) {
            fprintf(stderr, "Pack live: --live-dir is required\n");
            return 1;
        }
        u8 packed[16384];
        memset(packed, 0, sizeof(packed));
        int missing = 0;
        for (int i = 0; i < 8; i++) {
            u8 leaf[512];
            if (read_live_leaf(live_dir, 0x100 + i, leaf) == 0) {
                memcpy(packed + i * 512, leaf, 512);
            } else {
                missing++;
            }
            if (read_live_leaf(live_dir, 0x120 + i, leaf) == 0) {
                memcpy(packed + 0x1000 + i * 512, leaf, 512);
            } else {
                missing++;
            }
        }
        if (missing) {
            fprintf(stderr, "Pack live: missing %d of 16 UMD leaves\n", missing);
            return 1;
        }
        FILE *file = fopen(generated_path, "wb");
        if (!file) return 1;
        fwrite(packed, 1, sizeof(packed), file);
        fclose(file);
        printf("PACKED_LIVE 16 leaves exact 16384 bytes\n");
        return 0;
    }

    if (do_inverse_live) {
        u8 live[3584];
        memset(live, 0, sizeof(live));
        int live_count = 0;
        for (int i = 0; i < 7; i++) {
            u8 leaf[512];
            if (read_live_leaf(live_dir, 0x100 + i, leaf) == 0) {
                memcpy(live + i * 512, leaf, 512);
                live_count++;
            }
        }
        if (live_count < 7) {
            fprintf(stderr, "Inverse live: need 0x100-0x106 leaves\n");
            free(predata);
            free(mi_data);
            free(umdkey_data);
            return 1;
        }

        u8 candidate[1160];
        SomeStructure ss;
        CreateSS(&ss, fuse);
        inverse_genkey_pairs(&ss, predata, live, candidate, um2_alt_offsets, um2_hc095_offsets);
        fwrite(candidate, 1, sizeof(candidate), stdout);
        free(predata);
        free(mi_data);
        free(umdkey_data);
        return 0;
    }

    if (do_brute_hc095_seed && live_dir) {
        u8 base_seed[16];
        memcpy(base_seed, predata, 12);
        memset(base_seed + 12, 0, 4);
        int best = 16384 * 16;
        u8 best_seed[16];
        memcpy(best_seed, base_seed, sizeof(best_seed));
        u8 best_generated[16384];

        for (int off = 0; off < 12; off++) {
            for (int value = 0; value < 256; value++) {
                u8 candidate_predata[1160];
                memcpy(candidate_predata, predata, sizeof(candidate_predata));
                candidate_predata[off] = value;
                u8 generated[16384];
                memset(generated, 0, sizeof(generated));
                SomeStructure ss;
                CreateSS(&ss, fuse);
                int ret = GenKeys(&ss, candidate_predata, generated, mi, 77, keys, key_count);
                if (ret < 0) continue;
                int total = 0;
                for (int i = 0; i < 8; i++) {
                    for (int mirror = 0; mirror < 2; mirror++) {
                        u32 leaf = mirror ? 0x120 + i : 0x100 + i;
                        char path[512];
                        u8 live_leaf[512];
                        snprintf(path, sizeof(path), "%s/0x%04X.bin", live_dir, leaf);
                        FILE *live_file = fopen(path, "rb");
                        if (!live_file) {
                            snprintf(path, sizeof(path), "%s/keys/0x%04X.bin", live_dir, leaf);
                            live_file = fopen(path, "rb");
                        }
                        if (live_file) {
                            fread(live_leaf, 1, 512, live_file);
                            fclose(live_file);
                            for (int j = 0; j < 512; j++)
                                if (generated[i * 512 + j] != live_leaf[j]) total++;
                        }
                    }
                }
                if (total < best) {
                    best = total;
                    memcpy(best_seed, candidate_predata, 16);
                    memcpy(best_generated, generated, sizeof(best_generated));
                    fprintf(stderr, "HC_BEST_SEED %d off=%d value=%02X\n", best, off, value);
                }
                if (total == 0) {
                    FILE *file = fopen(generated_path, "wb");
                    if (file) {
                        fwrite(generated, 1, sizeof(generated), file);
                        fclose(file);
                    }
                    printf("HC_EXACT_SEED off=%d value=%02X\n", off, value);
                    free(predata); free(mi_data); free(umdkey_data);
                    return 0;
                }
            }
        }
        printf("HC_NO_EXACT_SEED differences=%d\n", best);
        FILE *file = fopen(generated_path, "wb");
        if (file) {
            fwrite(best_generated, 1, sizeof(best_generated), file);
            fclose(file);
        }
        free(predata); free(mi_data); free(umdkey_data);
        return 0;
    }

    if (do_brute_hc095_keybase && live_dir) {
        int best = 16384 * 16;
        u32 best_base = 0;
        u8 best_generated[16384];
        for (u32 base = 0x400; base < 0x1000; base += 16) {
            u8 live_key[16];
            for (int i = 0; i < 77; i++) {
                char path[512];
                u8 leaf[512];
                for (int mirror = 0; mirror < 2; mirror++) {
                    u32 leaf_id = mirror ? 0x120 : 0x100;
                    snprintf(path, sizeof(path), "%s/0x%04X.bin", live_dir, leaf_id);
                    FILE *live_file = fopen(path, "rb");
                    if (!live_file) {
                        snprintf(path, sizeof(path), "%s/keys/0x%04X.bin", live_dir, leaf_id);
                        live_file = fopen(path, "rb");
                    }
                    if (live_file) {
                        fread(leaf, 1, 512, live_file);
                        fclose(live_file);
                    }
                }
            }
            u8 generated[16384];
            memset(generated, 0, sizeof(generated));
            SomeStructure ss;
            CreateSS(&ss, fuse);
            int ret = GenKeys(&ss, predata, generated, mi, 77, keys, key_count);
            if (ret < 0) continue;
            int total = 0;
            for (int i = 0; i < 8; i++) {
                for (int mirror = 0; mirror < 2; mirror++) {
                    u32 leaf = mirror ? 0x120 + i : 0x100 + i;
                    char path[512];
                    u8 live_leaf[512];
                    snprintf(path, sizeof(path), "%s/0x%04X.bin", live_dir, leaf);
                    FILE *live_file = fopen(path, "rb");
                    if (!live_file) {
                        snprintf(path, sizeof(path), "%s/keys/0x%04X.bin", live_dir, leaf);
                        live_file = fopen(path, "rb");
                    }
                    if (live_file) {
                        fread(live_leaf, 1, 512, live_file);
                        fclose(live_file);
                        for (int j = 0; j < 512; j++)
                            if (generated[i * 512 + j] != live_leaf[j]) total++;
                    }
                }
            }
            if (total < best) {
                best = total;
                best_base = base;
                memcpy(best_generated, generated, sizeof(best_generated));
                fprintf(stderr, "HC_BEST_KEYBASE %d base=%04X\n", best, base);
            }
        }
        printf("HC_NO_EXACT_KEYBASE base=%04X differences=%d\n", best_base, best);
        FILE *file = fopen(generated_path, "wb");
        if (file) {
            fwrite(best_generated, 1, sizeof(best_generated), file);
            fclose(file);
        }
        free(predata); free(mi_data); free(umdkey_data);
        return 0;
    }

    if (do_beam_mi && live_dir) {
        typedef struct Beam {
            int differences;
            UmdIndex entries[77];
        } Beam;
        Beam current[12], next[12];
        int current_count = 1;
        memcpy(current[0].entries, mi, sizeof(current[0].entries));
        current[0].differences = 16384 * 16;

        u8 live[16384];
        memset(live, 0, sizeof(live));
        for (int i = 0; i < 8; i++) {
            for (int mirror = 0; mirror < 2; mirror++) {
                u32 leaf = mirror ? 0x120 + i : 0x100 + i;
                char path[512];
                snprintf(path, sizeof(path), "%s/0x%04X.bin", live_dir, leaf);
                FILE *file = fopen(path, "rb");
                if (!file) {
                    snprintf(path, sizeof(path), "%s/keys/0x%04X.bin", live_dir, leaf);
                    file = fopen(path, "rb");
                }
                if (file) {
                    fread(live + i * 512, 1, 512, file);
                    fclose(file);
                }
            }
        }

        for (int entry = 0; entry < 77; entry++) {
            int next_count = 0;
            for (int b = 0; b < current_count; b++) {
                UmdIndex trial[77];
                memcpy(trial, current[b].entries, sizeof(trial));
                for (int key_index = 0; key_index < key_count; key_index++) {
                    trial[entry].t = keys[key_index].t;
                    trial[entry].m = keys[key_index].m;
                    u8 generated[16384];
                    memset(generated, 0, sizeof(generated));
                    SomeStructure ss;
                    CreateSS(&ss, fuse);
                    if (GenKeys(&ss, predata, generated, trial, 77, keys, key_count) < 0)
                        continue;

                    int differences = 0;
                    for (int i = 0; i < 8; i++) {
                        char path[512];
                        u8 live_leaf[512];
                        for (int mirror = 0; mirror < 2; mirror++) {
                            u32 leaf = mirror ? 0x120 + i : 0x100 + i;
                            snprintf(path, sizeof(path), "%s/0x%04X.bin", live_dir, leaf);
                            FILE *file = fopen(path, "rb");
                            if (!file) {
                                snprintf(path, sizeof(path), "%s/keys/0x%04X.bin", live_dir, leaf);
                                file = fopen(path, "rb");
                            }
                            if (file) {
                                fread(live_leaf, 1, 512, file);
                                fclose(file);
                                for (int j = 0; j < 512; j++)
                                    if (generated[i * 512 + j] != live_leaf[j])
                                        differences++;
                            }
                        }
                    }

                    if (differences == 0) {
                        FILE *file = fopen(generated_path, "wb");
                        if (file) {
                            fwrite(generated, 1, sizeof(generated), file);
                            fclose(file);
                        }
                        printf("BEAM_EXACT entry=%d key=%d\n", entry, key_index);
                        free(predata); free(mi_data); free(umdkey_data);
                        return 0;
                    }

                    int pos = next_count;
                    if (next_count < 12) {
                        pos = next_count++;
                    } else {
                        pos = -1;
                        for (int n = 0; n < 12; n++)
                            if (differences < next[n].differences) {
                                pos = n;
                                break;
                            }
                        if (pos < 0) continue;
                    }
                    for (int n = pos + 1; n < next_count; n++) {
                        if (n >= 12) break;
                        next[n].differences = next[n - 1].differences;
                        memcpy(next[n].entries, next[n - 1].entries, sizeof(next[n].entries));
                    }
                    next[pos].differences = differences;
                    memcpy(next[pos].entries, trial, sizeof(next[pos].entries));
                }
            }
            memcpy(current, next, sizeof(current));
            current_count = next_count < 12 ? next_count : 12;
            fprintf(stderr, "BEAM entry=%d best=%d\n", entry, current[0].differences);
        }
        printf("BEAM_NO_EXACT differences=%d\n", current[0].differences);
        FILE *file = fopen(generated_path, "wb");
        if (file) {
            u8 generated[16384];
            memset(generated, 0, sizeof(generated));
            SomeStructure ss;
            CreateSS(&ss, fuse);
            GenKeys(&ss, predata, generated, current[0].entries, 77, keys, key_count);
            fwrite(generated, 1, sizeof(generated), file);
            fclose(file);
        }
        free(predata); free(mi_data); free(umdkey_data);
        return 0;
    }

    if (do_coordinate_descent_mi && live_dir) {
        int best = 16384 * 16;
        u8 best_generated[16384];
        for (int restart = 0; restart < 20; restart++) {
            UmdIndex replaced[77];
            memcpy(replaced, mi, sizeof(replaced));
            unsigned int state = 0x08808800u + restart * 0x9E3779B9u;
            int perturb_count = restart == 0 ? 0 : 5 + restart % 12;
            for (int p = 0; p < perturb_count; p++) {
                state = state * 1664525u + 1013904223u;
                int entry = (int)((state >> 8) % 77);
                state = state * 1664525u + 1013904223u;
                int key_index = (int)((state >> 8) % key_count);
                replaced[entry].t = keys[key_index].t;
                replaced[entry].m = keys[key_index].m;
            }

            for (int pass = 0; pass < 20; pass++) {
                int changed = 0;
                for (int entry = 0; entry < 77; entry++) {
                    UmdIndex original = replaced[entry];
                    int entry_best = best;
                    UmdIndex entry_value = original;
                    u8 entry_generated[16384];
                    for (int key_index = 0; key_index < key_count; key_index++) {
                        replaced[entry].t = keys[key_index].t;
                        replaced[entry].m = keys[key_index].m;
                        u8 generated[16384];
                        memset(generated, 0, sizeof(generated));
                        SomeStructure ss;
                        CreateSS(&ss, fuse);
                        if (GenKeys(&ss, predata, generated, replaced, 77, keys, key_count) < 0)
                            continue;

                        int total = 0;
                        for (int i = 0; i < 8; i++) {
                            for (int mirror = 0; mirror < 2; mirror++) {
                                u32 leaf = mirror ? 0x120 + i : 0x100 + i;
                                char path[512];
                                snprintf(path, sizeof(path), "%s/0x%04X.bin", live_dir, leaf);
                                FILE *live_file = fopen(path, "rb");
                                if (!live_file) {
                                    snprintf(path, sizeof(path), "%s/keys/0x%04X.bin", live_dir, leaf);
                                    live_file = fopen(path, "rb");
                                }
                                if (live_file) {
                                    u8 live_leaf[512];
                                    fread(live_leaf, 1, 512, live_file);
                                    fclose(live_file);
                                    for (int j = 0; j < 512; j++)
                                        if (generated[i * 512 + j] != live_leaf[j])
                                            total++;
                                }
                            }
                        }

                        if (total < entry_best) {
                            entry_best = total;
                            entry_value.t = keys[key_index].t;
                            entry_value.m = keys[key_index].m;
                            memcpy(entry_generated, generated, sizeof(entry_generated));
                        }
                        if (total == 0) {
                            FILE *file = fopen(generated_path, "wb");
                            if (file) fwrite(generated, 1, sizeof(generated), file);
                            if (file) fclose(file);
                            printf("COORDINATE_EXACT restart=%d pass=%d entry=%d key=%d\n",
                                   restart, pass, entry, key_index);
                            free(predata); free(mi_data); free(umdkey_data);
                            return 0;
                        }
                    }
                    replaced[entry] = entry_value;
                    if (entry_best < best) {
                        best = entry_best;
                        changed++;
                        memcpy(best_generated, entry_generated, sizeof(best_generated));
                        fprintf(stderr, "COORDINATE_BEST restart=%d pass=%d differences=%d entry=%d t=%08X m=%08X\n",
                                restart, pass, best, entry, entry_value.t, entry_value.m);
                    } else {
                        replaced[entry] = original;
                    }
                }
                if (!changed) break;
            }
        }
        printf("COORDINATE_NO_EXACT differences=%d\n", best);
        FILE *file = fopen(generated_path, "wb");
        if (file) {
            fwrite(best_generated, 1, sizeof(best_generated), file);
            fclose(file);
        }
        free(predata); free(mi_data); free(umdkey_data);
        return 0;
    }

    if (do_descent_mi && live_dir) {
        UmdIndex replaced[77];
        memcpy(replaced, mi, sizeof(replaced));
        int best = 16384 * 16;
        u8 best_generated[16384];

        for (int pass = 0; pass < 8; pass++) {
            int pass_changed = 0;
            for (int entry = 0; entry < 77; entry++) {
                int entry_best = best;
                UmdIndex entry_best_value = replaced[entry];

                for (int key_index = 0; key_index < key_count; key_index++) {
                    UmdIndex trial[77];
                    memcpy(trial, replaced, sizeof(trial));
                    trial[entry].t = keys[key_index].t;
                    trial[entry].m = keys[key_index].m;

                    u8 generated[16384];
                    memset(generated, 0, sizeof(generated));
                    SomeStructure ss;
                    CreateSS(&ss, fuse);
                    int ret = GenKeys(&ss, predata, generated, trial, 77, keys, key_count);
                    if (ret < 0) continue;

                    int total = 0;
                    for (int i = 0; i < 8; i++) {
                        for (int mirror = 0; mirror < 2; mirror++) {
                            u32 leaf = mirror ? 0x120 + i : 0x100 + i;
                            char path[512];
                            u8 live_leaf[512];
                            snprintf(path, sizeof(path), "%s/0x%04X.bin", live_dir, leaf);
                            FILE *live_file = fopen(path, "rb");
                            if (!live_file) {
                                snprintf(path, sizeof(path), "%s/keys/0x%04X.bin", live_dir, leaf);
                                live_file = fopen(path, "rb");
                            }
                            if (live_file) {
                                fread(live_leaf, 1, 512, live_file);
                                fclose(live_file);
                                for (int j = 0; j < 512; j++)
                                    if (generated[i * 512 + j] != live_leaf[j]) total++;
                            }
                        }
                    }

                    if (total < entry_best) {
                        entry_best = total;
                        entry_best_value.t = keys[key_index].t;
                        entry_best_value.m = keys[key_index].m;
                        if (total < best) {
                            best = total;
                            memcpy(best_generated, generated, sizeof(best_generated));
                        }
                    }
                    if (total == 0) {
                        FILE *file = fopen(generated_path, "wb");
                        if (file) {
                            fwrite(generated, 1, sizeof(generated), file);
                            fclose(file);
                        }
                        printf("EXACT_MI_DESCENT entry=%d key=%d\n", entry, key_index);
                        free(predata); free(mi_data); free(umdkey_data);
                        return 0;
                    }
                }

                if (entry_best_value.t != replaced[entry].t ||
                    entry_best_value.m != replaced[entry].m) {
                    replaced[entry] = entry_best_value;
                    pass_changed++;
                    fprintf(stderr, "DESCENT pass=%d entry=%d t=%08X m=%08X best=%d\n",
                            pass, entry, entry_best_value.t, entry_best_value.m, entry_best);
                }
            }
            fprintf(stderr, "DESCENT_PASS pass=%d changed=%d best=%d\n", pass, pass_changed, best);
            if (!pass_changed) break;
        }

        FILE *file = fopen(generated_path, "wb");
        if (file) {
            fwrite(best_generated, 1, sizeof(best_generated), file);
            fclose(file);
        }
        printf("NO_EXACT_MI_DESCENT differences=%d\n", best);
        free(predata); free(mi_data); free(umdkey_data);
        return 0;
    }

    if (do_brute_mi_entry_fixed_many && live_dir) {
        int best = 16384 * 16;
        int best_entry = -1;
        int best_key = -1;
        u8 best_generated[16384];

        for (int entry = 9; entry < 77; entry++) {
            if (entry == 30 || entry == 35) continue;
            for (int key_index = 0; key_index < key_count; key_index++) {
                UmdIndex replaced[77];
                memcpy(replaced, mi, sizeof(replaced));
                replaced[0].t=0x6; replaced[0].m=0x80000000;
                replaced[1].t=0xF; replaced[1].m=0x80000000;
                replaced[2].t=0x16; replaced[2].m=0x80000000;
                replaced[4].t=0x26; replaced[4].m=0x80000000;
                replaced[6].t=0x36; replaced[6].m=0x80000000;
                replaced[7].t=0x3F; replaced[7].m=0x80000000;
                replaced[8].t=0x46; replaced[8].m=0x80000000;
                replaced[30].t=0x4042; replaced[30].m=0;
                replaced[35].t=0x080848; replaced[35].m=0;
                replaced[entry].t=keys[key_index].t;
                replaced[entry].m=keys[key_index].m;

                u8 generated[16384];
                memset(generated, 0, sizeof(generated));
                SomeStructure ss;
                CreateSS(&ss, fuse);
                int ret = GenKeys(&ss, predata, generated, replaced, 77, keys, key_count);
                if (ret < 0) continue;

                int total = 0;
                for (int i = 0; i < 8; i++) {
                    for (int mirror = 0; mirror < 2; mirror++) {
                        u32 leaf = mirror ? 0x120+i : 0x100+i;
                        char path[512]; u8 live_leaf[512];
                        snprintf(path,sizeof(path),"%s/0x%04X.bin",live_dir,leaf);
                        FILE *live_file=fopen(path,"rb");
                        if (!live_file) {
                            snprintf(path,sizeof(path),"%s/keys/0x%04X.bin",live_dir,leaf);
                            live_file=fopen(path,"rb");
                        }
                        if (live_file) {
                            fread(live_leaf,1,512,live_file); fclose(live_file);
                            for(int j=0;j<512;j++) if(generated[i*512+j]!=live_leaf[j]) total++;
                        }
                    }
                }
                if (total<best) {
                    best=total; best_entry=entry; best_key=key_index; memcpy(best_generated,generated,sizeof(best_generated));
                    fprintf(stderr,"BEST_FIXED_MANY %d entry=%d key=%d t=%08X m=%08X\n",best,entry,key_index,keys[key_index].t,keys[key_index].m);
                }
                if (total==0) {
                    FILE *file=fopen(generated_path,"wb");
                    if(file){fwrite(generated,1,sizeof(generated),file);fclose(file);}
                    printf("EXACT_FIXED_MANY entry=%d key=%d\n",entry,key_index);
                    free(predata);free(mi_data);free(umdkey_data);return 0;
                }
            }
        }
        printf("NO_EXACT_FIXED_MANY entry=%d key=%d differences=%d\n",best_entry,best_key,best);
        FILE *file=fopen(generated_path,"wb");
        if(file){fwrite(best_generated,1,sizeof(best_generated),file);fclose(file);}
        free(predata);free(mi_data);free(umdkey_data);return 0;
    }

    if (do_brute_mi_entry_fixed_five && live_dir) {
        int best = 16384 * 16;
        int best_entry = -1;
        int best_key = -1;
        u8 best_generated[16384];

        for (int entry = 7; entry < 77; entry++) {
            for (int key_index = 0; key_index < key_count; key_index++) {
                UmdIndex replaced[77];
                memcpy(replaced, mi, sizeof(replaced));
                replaced[0].t = 0x00000006;
                replaced[0].m = 0x80000000;
                replaced[1].t = 0x0000000F;
                replaced[1].m = 0x80000000;
                replaced[2].t = 0x00000016;
                replaced[2].m = 0x80000000;
                replaced[4].t = 0x00000026;
                replaced[4].m = 0x80000000;
                replaced[6].t = 0x00000036;
                replaced[6].m = 0x80000000;
                replaced[entry].t = keys[key_index].t;
                replaced[entry].m = keys[key_index].m;

                u8 generated[16384];
                memset(generated, 0, sizeof(generated));
                SomeStructure ss;
                CreateSS(&ss, fuse);
                int ret = GenKeys(&ss, predata, generated, replaced, 77, keys, key_count);
                if (ret < 0) continue;

                int total = 0;
                for (int i = 0; i < 8; i++) {
                    for (int mirror = 0; mirror < 2; mirror++) {
                        u32 leaf = mirror ? 0x120 + i : 0x100 + i;
                        char path[512];
                        u8 live_leaf[512];
                        snprintf(path, sizeof(path), "%s/0x%04X.bin", live_dir, leaf);
                        FILE *live_file = fopen(path, "rb");
                        if (!live_file) {
                            snprintf(path, sizeof(path), "%s/keys/0x%04X.bin", live_dir, leaf);
                            live_file = fopen(path, "rb");
                        }
                        if (live_file) {
                            fread(live_leaf, 1, 512, live_file);
                            fclose(live_file);
                            for (int j = 0; j < 512; j++)
                                if (generated[i * 512 + j] != live_leaf[j]) total++;
                        }
                    }
                }

                if (total < best) {
                    best = total;
                    best_entry = entry;
                    best_key = key_index;
                    memcpy(best_generated, generated, sizeof(best_generated));
                    fprintf(stderr, "BEST_FIXED_FIVE %d entry=%d key=%d t=%08X m=%08X\n",
                            best, entry, key_index, keys[key_index].t, keys[key_index].m);
                }
                if (total == 0) {
                    FILE *file = fopen(generated_path, "wb");
                    if (file) {
                        fwrite(generated, 1, sizeof(generated), file);
                        fclose(file);
                    }
                    printf("EXACT_FIXED_FIVE entry=%d key=%d\n", entry, key_index);
                    free(predata);
                    free(mi_data);
                    free(umdkey_data);
                    return 0;
                }
            }
        }
        printf("NO_EXACT_FIXED_FIVE entry=%d key=%d differences=%d\n", best_entry, best_key, best);
        FILE *file = fopen(generated_path, "wb");
        if (file) {
            fwrite(best_generated, 1, sizeof(best_generated), file);
            fclose(file);
        }
        free(predata);
        free(mi_data);
        free(umdkey_data);
        return 0;
    }

    if (do_brute_mi_entry_fixed && live_dir) {
        int best = 16384 * 16;
        int best_entry = -1;
        int best_key = -1;
        u8 best_generated[16384];

        for (int entry = 1; entry < 77; entry++) {
            for (int key_index = 0; key_index < key_count; key_index++) {
                UmdIndex replaced[77];
                memcpy(replaced, mi, sizeof(replaced));
                replaced[0].t = 0x00000006;
                replaced[0].m = 0x80000000;
                replaced[entry].t = keys[key_index].t;
                replaced[entry].m = keys[key_index].m;

                u8 generated[16384];
                memset(generated, 0, sizeof(generated));
                SomeStructure ss;
                CreateSS(&ss, fuse);
                int ret = GenKeys(&ss, predata, generated, replaced, 77, keys, key_count);
                if (ret < 0) continue;

                int total = 0;
                for (int i = 0; i < 8; i++) {
                    char path[512];
                    u8 live_leaf[512];
                    for (int mirror = 0; mirror < 2; mirror++) {
                        u32 leaf = mirror ? 0x120 + i : 0x100 + i;
                        snprintf(path, sizeof(path), "%s/0x%04X.bin", live_dir, leaf);
                        FILE *live_file = fopen(path, "rb");
                        if (!live_file) {
                            snprintf(path, sizeof(path), "%s/keys/0x%04X.bin", live_dir, leaf);
                            live_file = fopen(path, "rb");
                        }
                        if (live_file) {
                            fread(live_leaf, 1, 512, live_file);
                            fclose(live_file);
                            for (int j = 0; j < 512; j++)
                                if (generated[i * 512 + j] != live_leaf[j]) total++;
                        }
                    }
                }

                if (total < best) {
                    best = total;
                    best_entry = entry;
                    best_key = key_index;
                    memcpy(best_generated, generated, sizeof(best_generated));
                    fprintf(stderr, "BEST_FIXED %d entry=%d key=%d t=%08X m=%08X\n",
                            best, entry, key_index, keys[key_index].t, keys[key_index].m);
                }
                if (total == 0) {
                    FILE *file = fopen(generated_path, "wb");
                    if (file) {
                        fwrite(generated, 1, sizeof(generated), file);
                        fclose(file);
                    }
                    printf("EXACT_FIXED entry=%d key=%d\n", entry, key_index);
                    free(predata);
                    free(mi_data);
                    free(umdkey_data);
                    return 0;
                }
            }
        }
        printf("NO_EXACT_FIXED entry=%d key=%d differences=%d\n", best_entry, best_key, best);
        FILE *file = fopen(generated_path, "wb");
        if (file) {
            fwrite(best_generated, 1, sizeof(best_generated), file);
            fclose(file);
        }
        free(predata);
        free(mi_data);
        free(umdkey_data);
        return 0;
    }

    if (do_brute_mi_entry && live_dir) {
        int best = 16384 * 16;
        int best_entry = -1;
        int best_key = -1;
        u8 best_generated[16384];

        for (int entry = 0; entry < 77; entry++) {
            for (int key_index = 0; key_index < key_count; key_index++) {
                UmdIndex replaced[77];
                memcpy(replaced, mi, sizeof(replaced));
                replaced[entry].t = keys[key_index].t;
                replaced[entry].m = keys[key_index].m;

                u8 generated[16384];
                memset(generated, 0, sizeof(generated));
                SomeStructure ss;
                CreateSS(&ss, fuse);
                int ret = GenKeys(&ss, predata, generated, replaced, 77, keys, key_count);
                if (ret < 0) continue;

                int total = 0;
                for (int i = 0; i < 8; i++) {
                    char path[512];
                    u8 live_leaf[512];
                    snprintf(path, sizeof(path), "%s/0x%04X.bin", live_dir, 0x100 + i);
                    FILE *live_file = fopen(path, "rb");
                    if (live_file) {
                        fread(live_leaf, 1, 512, live_file);
                        fclose(live_file);
                        for (int j = 0; j < 512; j++) {
                            if (generated[i * 512 + j] != live_leaf[j]) total++;
                        }
                    }
                    snprintf(path, sizeof(path), "%s/0x%04X.bin", live_dir, 0x120 + i);
                    live_file = fopen(path, "rb");
                    if (live_file) {
                        fread(live_leaf, 1, 512, live_file);
                        fclose(live_file);
                        for (int j = 0; j < 512; j++) {
                            if (generated[i * 512 + j] != live_leaf[j]) total++;
                        }
                    }
                }

                if (total < best) {
                    best = total;
                    best_entry = entry;
                    best_key = key_index;
                    memcpy(best_generated, generated, sizeof(best_generated));
                    fprintf(stderr, "BEST %d entry=%d key=%d t=%08X m=%08X\n",
                            best, entry, key_index,
                            keys[key_index].t, keys[key_index].m);
                }
                if (total == 0) {
                    if (generated_path) {
                        FILE *file = fopen(generated_path, "wb");
                        fwrite(generated, 1, sizeof(generated), file);
                        fclose(file);
                    }
                    printf("EXACT entry=%d key=%d\n", entry, key_index);
                    free(predata);
                    free(mi_data);
                    free(umdkey_data);
                    return 0;
                }
            }
        }
        printf("NO_EXACT entry=%d key=%d differences=%d\n",
               best_entry, best_key, best);
        if (generated_path) {
            FILE *file = fopen(generated_path, "wb");
            fwrite(best_generated, 1, sizeof(best_generated), file);
            fclose(file);
        }
        free(predata);
        free(mi_data);
        free(umdkey_data);
        return 0;
    }

    if (do_brute_low48) {
        int best = 16384 * 16;
        uint64_t best_fuse = 0;
        u8 best_generated[16384];

        for (uint32_t high = 0; high < 65536; high++) {
            for (int placement = 0; placement < 3; placement++) {
            uint64_t candidate =
                ((uint64_t)high << 48) |
                ((brute_low48 & ((uint64_t)0xFFFFFFFFFFFFULL)) << (placement * 8));
            u8 generated[16384];
            memset(generated, 0, sizeof(generated));
            SomeStructure ss;
            CreateSS(&ss, candidate);
            int ret = GenKeys(&ss, predata, generated, mi, 77, keys, key_count);
            if (ret < 0) continue;

            int total = 0;
            int live_leaf_count = 0;
            if (live_dir) {
                for (int i = 0; i < 8; i++) {
                    char path[512];
                    u8 live[512];
                    snprintf(path, sizeof(path), "%s/0x%04X.bin", live_dir, 0x100 + i);
                    FILE *live_file = fopen(path, "rb");
                    if (!live_file) continue;
                    fread(live, 1, 512, live_file);
                    fclose(live_file);
                    live_leaf_count++;
                    for (int j = 0; j < 512; j++) {
                        if (generated[i * 512 + j] != live[j]) total++;
                    }
                    snprintf(path, sizeof(path), "%s/0x%04X.bin", live_dir, 0x120 + i);
                    live_file = fopen(path, "rb");
                    if (live_file) {
                        fread(live, 1, 512, live_file);
                        fclose(live_file);
                        live_leaf_count++;
                        for (int j = 0; j < 512; j++) {
                            if (generated[i * 512 + j] != live[j]) total++;
                        }
                    }
                }
            }

            if (total < best) {
                best = total;
                best_fuse = candidate;
                memcpy(best_generated, generated, sizeof(best_generated));
                fprintf(stderr, "BEST %d 0x%016llX\n", best, (unsigned long long)candidate);
            }
            if (total == 0) {
                if (generated_path) {
                    FILE *file = fopen(generated_path, "wb");
                    fwrite(generated, 1, sizeof(generated), file);
                    fclose(file);
                }
                printf("EXACT 0x%016llX\n", (unsigned long long)candidate);
                free(predata);
                free(mi_data);
                free(umdkey_data);
                return 0;
            }
            }
        }

        printf("NO_EXACT best=0x%016llX differences=%d\n",
               (unsigned long long)best_fuse, best);
        if (generated_path) {
            FILE *file = fopen(generated_path, "wb");
            fwrite(best_generated, 1, sizeof(best_generated), file);
            fclose(file);
        }
        free(predata);
        free(mi_data);
        free(umdkey_data);
        return 0;
    }

    u8 generated[16384];
    SomeStructure ss;
    CreateSS(&ss, fuse);
    int ret = GenKeys(&ss, predata, generated, mi, 77, keys, key_count);

    FILE *file = fopen(generated_path, "wb");
    if (!file) return 1;
    fwrite(generated, 1, sizeof(generated), file);
    fclose(file);

    printf("ret=%d generated=%s\n", ret, generated_path);

    if (live_dir) {
        int total = 0;
        int live_leaf_count = 0;
        for (int i = 0; i < 8; i++) {
            u8 live[512];
            if (read_live_leaf(live_dir, 0x100 + i, live) != 0) continue;
            live_leaf_count++;
            int differences = 0;
            for (int j = 0; j < 512; j++) {
                if (generated[i * 512 + j] != live[j]) differences++;
            }
            if (read_live_leaf(live_dir, 0x120 + i, live) == 0) {
                for (int j = 0; j < 512; j++) {
                    if (generated[i * 512 + j] != live[j]) differences++;
                }
            }
            total += differences;
            printf("0x%04X/%04X differences=%d\n", 0x100 + i, 0x120 + i, differences);
        }
        if (live_leaf_count == 0) {
            printf("NO_LIVE_LEAVES\n");
        } else {
            printf("total_differences=%d\n", total);
        }
    }

    if (do_mutation_one_bit && live_dir) {
        typedef struct {
            int differences;
            char kind;
            int offset;
            int bit;
        } Mutation;

        Mutation top[30];
        int top_count = 0;
        for (int i = 0; i < 30; i++) {
            top[i].differences = 16384 * 16;
        }

        u8 live[4096];
        memset(live, 0, sizeof(live));
        for (int i = 0; i < 8; i++) {
            char path[512];
            snprintf(path, sizeof(path), "%s/0x%04X.bin", live_dir, 0x100 + i);
            FILE *live_file = fopen(path, "rb");
            if (live_file) {
                fread(live + i * 512, 1, 512, live_file);
                fclose(live_file);
            }
            snprintf(path, sizeof(path), "%s/0x%04X.bin", live_dir, 0x120 + i);
        }

        u8 mutation[16384];
        for (int offset = 0; offset < 1160; offset++) {
            for (int bit = 0; bit < 8; bit++) {
                u8 mutated_predata[1160];
                memcpy(mutated_predata, predata, 1160);
                mutated_predata[offset] ^= (u8)(1 << bit);
                memset(mutation, 0, sizeof(mutation));
                SomeStructure ss;
                CreateSS(&ss, fuse);
                int ret = GenKeys(&ss, mutated_predata, mutation, mi, 77, keys, key_count);
                if (ret < 0) continue;
                int differences = 0;
                for (int i = 0; i < 8; i++) {
                    char path[512];
                    u8 mirror[512];
                    snprintf(path, sizeof(path), "%s/0x%04X.bin", live_dir, 0x100 + i);
                    FILE *live_file = fopen(path, "rb");
                    if (live_file) {
                        fread(mirror, 1, 512, live_file);
                        fclose(live_file);
                        for (int j = 0; j < 512; j++) {
                            if (mutation[i * 512 + j] != mirror[j]) differences++;
                        }
                    }
                    snprintf(path, sizeof(path), "%s/0x%04X.bin", live_dir, 0x120 + i);
                    live_file = fopen(path, "rb");
                    if (live_file) {
                        fread(mirror, 1, 512, live_file);
                        fclose(live_file);
                        for (int j = 0; j < 512; j++) {
                            if (mutation[i * 512 + j] != mirror[j]) differences++;
                        }
                    }
                }

                if (top_count < 30) {
                    top[top_count].differences = differences;
                    top[top_count].kind = 'P';
                    top[top_count].offset = offset;
                    top[top_count].bit = bit;
                    top_count++;
                } else {
                    int worst = 0;
                    for (int i = 1; i < 30; i++) {
                        if (top[i].differences > top[worst].differences) worst = i;
                    }
                    if (differences < top[worst].differences) {
                        top[worst].differences = differences;
                        top[worst].kind = 'P';
                        top[worst].offset = offset;
                        top[worst].bit = bit;
                    }
                }
            }
        }

        for (int i = 0; i < 30; i++) {
            for (int j = i + 1; j < 30; j++) {
                if (top[j].differences < top[i].differences) {
                    Mutation swap = top[i];
                    top[i] = top[j];
                    top[j] = swap;
                }
            }
        }
        for (int offset = 0; offset < 616; offset++) {
            for (int bit = 0; bit < 8; bit++) {
                u8 mutated_mi[616];
                memcpy(mutated_mi, mi_data, 616);
                mutated_mi[offset] ^= (u8)(1 << bit);

                UmdIndex mutated_mi_entries[77];
                for (int i = 0; i < 77; i++) {
                    mutated_mi_entries[i].t = *(int *)(mutated_mi + i * 8);
                    mutated_mi_entries[i].m = *(int *)(mutated_mi + i * 8 + 4);
                }

                u8 mutation[16384];
                memset(mutation, 0, sizeof(mutation));
                SomeStructure ss;
                CreateSS(&ss, fuse);
                int ret = GenKeys(&ss, predata, mutation, mutated_mi_entries, 77, keys, key_count);
                if (ret < 0) continue;

                int differences = 0;
                for (int i = 0; i < 8; i++) {
                    char path[512];
                    u8 mirror[512];
                    snprintf(path, sizeof(path), "%s/0x%04X.bin", live_dir, 0x100 + i);
                    FILE *live_file = fopen(path, "rb");
                    if (live_file) {
                        fread(mirror, 1, 512, live_file);
                        fclose(live_file);
                        for (int j = 0; j < 512; j++) {
                            if (mutation[i * 512 + j] != mirror[j]) differences++;
                        }
                    }
                    snprintf(path, sizeof(path), "%s/0x%04X.bin", live_dir, 0x120 + i);
                    live_file = fopen(path, "rb");
                    if (live_file) {
                        fread(mirror, 1, 512, live_file);
                        fclose(live_file);
                        for (int j = 0; j < 512; j++) {
                            if (mutation[i * 512 + j] != mirror[j]) differences++;
                        }
                    }
                }

                if (differences < top[29].differences) {
                    top[29].differences = differences;
                    top[29].kind = 'M';
                    top[29].offset = offset;
                    top[29].bit = bit;
                    for (int i = 0; i < 29; i++) {
                        for (int j = i + 1; j < 30; j++) {
                            if (top[j].differences < top[i].differences) {
                                Mutation swap = top[i];
                                top[i] = top[j];
                                top[j] = swap;
                            }
                        }
                    }
                }
            }
        }
        for (int entry = 0; entry < 77; entry++) {
            for (int key_index = 0; key_index < key_count; key_index++) {
                UmdIndex replaced_mi[77];
                for (int i = 0; i < 77; i++) replaced_mi[i] = mi[i];
                replaced_mi[entry].t = keys[key_index].t;
                replaced_mi[entry].m = keys[key_index].m;

                u8 mutation[16384];
                memset(mutation, 0, sizeof(mutation));
                SomeStructure ss;
                CreateSS(&ss, fuse);
                int ret = GenKeys(&ss, predata, mutation, replaced_mi, 77, keys, key_count);
                if (ret < 0) continue;

                int differences = 0;
                for (int i = 0; i < 8; i++) {
                    char path[512];
                    u8 live_leaf[512];
                    snprintf(path, sizeof(path), "%s/0x%04X.bin", live_dir, 0x100 + i);
                    FILE *live_file = fopen(path, "rb");
                    if (live_file) {
                        fread(live_leaf, 1, 512, live_file);
                        fclose(live_file);
                        for (int j = 0; j < 512; j++) {
                            if (mutation[i * 512 + j] != live_leaf[j]) differences++;
                        }
                    }
                    snprintf(path, sizeof(path), "%s/0x%04X.bin", live_dir, 0x120 + i);
                    live_file = fopen(path, "rb");
                    if (live_file) {
                        fread(live_leaf, 1, 512, live_file);
                        fclose(live_file);
                        for (int j = 0; j < 512; j++) {
                            if (mutation[i * 512 + j] != live_leaf[j]) differences++;
                        }
                    }
                }

                if (differences < top[29].differences) {
                    top[29].differences = differences;
                    top[29].kind = 'I';
                    top[29].offset = entry;
                    top[29].bit = key_index;
                    for (int i = 0; i < 29; i++) {
                        for (int j = i + 1; j < 30; j++) {
                            if (top[j].differences < top[i].differences) {
                                Mutation swap = top[i];
                                top[i] = top[j];
                                top[j] = swap;
                            }
                        }
                    }
                }
            }
        }
        printf("MUTATIONS\n");
        for (int i = 0; i < top_count; i++) {
            if (top[i].kind == 'I') {
                printf("%d mi-entry=%d key-index=%d\n",
                       top[i].differences, top[i].offset, top[i].bit);
            } else if (top[i].kind == 'M') {
                printf("%d mi offset=0x%X bit=%d\n",
                       top[i].differences, top[i].offset, top[i].bit);
            } else {
                printf("%d predata offset=0x%X bit=%d\n",
                       top[i].differences, top[i].offset, top[i].bit);
            }
        }
    }

    free(predata);
    free(mi_data);
    free(umdkey_data);
    return 0;
}
