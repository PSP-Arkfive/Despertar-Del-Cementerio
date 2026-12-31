#!/usr/bin/env python3

import argparse
import hashlib
import re
import sys
from pathlib import Path
from zipfile import ZipFile, BadZipFile

from Crypto.Cipher import AES


IDSKEY0 = bytes([
    0x47, 0x5E, 0x09, 0xF4, 0xA2, 0x37, 0xDA, 0x9B,
    0xEF, 0xFF, 0x3B, 0xC0, 0x77, 0x14, 0x3D, 0x8A
])

UMDKEYS = {}


def aes_encrypt(block, key):
    return AES.new(key, AES.MODE_ECB).encrypt(block)


def aes_decrypt(block, key):
    return AES.new(key, AES.MODE_ECB).decrypt(block)


def xor_bytes(a, b):
    return bytes(x ^ y for x, y in zip(a, b))


def p1(buf):
    m = bytearray(0x40)
    m[:0x3C] = buf[:0x3C]
    rr = (0x01, 0x0F, 0x36, 0x78, 0x40)

    for i in range(0x3C):
        ss = []
        for c in rr:
            x = 0
            y = m[i]
            while c:
                if c & 1:
                    x ^= y & 0xFF
                y = y << 1
                if y & 0x100:
                    y ^= 0x11D
                c >>= 1
            ss.append(x)

        for j in range(5):
            m[i + j] ^= ss[j]

    buf[0x3C:0x40] = m[0x3C:0x40]


def generate_signcheck(fuse_bytes):
    ss = bytearray(16)
    ss[:8] = fuse_bytes
    sg_key1 = (fuse_bytes + b"\0" * 8)[:8] * 2
    sg_key2 = bytes(sg_key1)

    for i in range(3):
        sg_key2 = aes_encrypt(sg_key2, IDSKEY0)
        sg_key1 = aes_decrypt(sg_key1, IDSKEY0)

    sg_key = sg_key2
    out = bytearray(0x40)

    for i in range(3):
        for j in range(3):
            sg_key1 = aes_encrypt(sg_key1, sg_key)
        out[i * 16:(i + 1) * 16] = sg_key1

    out[0x30:0x38] = fuse_bytes
    p1(out)
    return out


def encrypt_region(scheck, data, size):
    n = 3
    v = size // 16
    a = size & 0x0F
    r = None
    k1 = bytearray(16)

    if a != 0 or (size == 0 and (n & 1)):
        v += 1
        r = k1
        r[:a] = data[size - a:size]
        r[a] = 0x80
        r[a + 1:] = bytes(16 - a - 1)
    else:
        r = data[(v * 16) - 16:v * 16]

    out = bytearray(16)

    if n & 1:
        out[:] = bytes(16)
    for i in range(v - 1):
        out[:] = xor_bytes(out, data[i * 16:(i + 1) * 16])
        out[:] = aes_encrypt(bytes(out), scheck)

    if v > 0:
        out[:] = xor_bytes(out, r)

    k2 = aes_encrypt(bytes(16), scheck)
    k2 = bytearray(k2)
    a_blocks = 2 if a else 1

    for i in range(a_blocks):
        high = 1 if k2[0] & 0x80 else 0
        shifted = bytearray(16)
        for j in range(15):
            shifted[j] = ((k2[j + 1] & 0x80) >> 7) | ((k2[j] << 1) & 0xFF)
        shifted[15] = (k2[15] << 1) & 0xFF
        if high:
            shifted[15] ^= 0x87
        k2 = shifted

    out[:] = xor_bytes(out, k2)
    out[:] = aes_encrypt(bytes(out), scheck)
    return bytes(out)


def parse_arrays(path):
    text = path.read_text()
    arrays = {}
    pattern = re.compile(r'u8\s+(\w+)\[(\d+)\]\s*=\s*\{(.*?)\};', re.S)
    for match in pattern.finditer(text):
        name = match.group(1)
        size = int(match.group(2))
        values = bytes(int(x, 16) for x in re.findall(r'0x([0-9A-Fa-f]{1,2})', match.group(3)))
        if len(values) == size:
            arrays[name] = values
    return arrays


def parse_umdkeys(path):
    text = path.read_text()
    start = text.find("UmdKey umdkeys")
    table = text[start:] if start >= 0 else text
    entries = {}

    pattern = re.compile(
        r'\{\s*(0x[0-9A-Fa-f]+)\s*,\s*(0x[0-9A-Fa-f]+)\s*,'
        r'\s*\{([^}]*)\}\s*\}',
        re.S,
    )
    for match in pattern.finditer(table):
        t = int(match.group(1), 16)
        m = int(match.group(2), 16)
        key = bytes(int(x, 16) for x in re.findall(r'0x([0-9A-Fa-f]{1,2})', match.group(3)))
        if len(key) == 16:
            entries[(t, m)] = key
    return entries


def create_ss(fuseid):
    low = fuseid & 0xFFFFFFFF
    high = (fuseid >> 32) & 0xFFFFFFFF
    ss3 = high.to_bytes(4, "little") + low.to_bytes(4, "little")
    ss1 = bytearray(8)
    ss1[0:4] = ss3[3::-1]
    ss1[4:8] = ss3[7:3:-1]
    return bytes(ss1)


def gen_keys(fuse_bytes, predata, mi):
    out = bytearray(0x4000)
    out[:0x478] = predata[0x10:0x488]

    signcheck = generate_signcheck(fuse_bytes)
    c = bytearray(0x40)
    c[:0x40] = signcheck

    ctx_key = c[0x20:0x30]
    ctx = AES.new(ctx_key, AES.MODE_ECB)
    c[0x10:0x20] = ctx.encrypt(c[0x10:0x20])
    c[0x10:0x20] = ctx.encrypt(c[0x10:0x20])
    c[0x00:0x10] = ctx.encrypt(c[0x00:0x10])
    c[0x00:0x10] = ctx.encrypt(c[0x00:0x10])
    c[0x00:0x10] = ctx.encrypt(c[0x00:0x10])

    buf = out
    for block in range(6):
        base = block * 0xB8
        decrypt_key = b"FlashROM PreCalc".ljust(16, b"\0")
        encrypt_key = c[0x10:0x20]

        for j in range(0, 32, 16):
            pos = base + 0xC0 + j
            buf[pos:pos + 16] = aes_decrypt(buf[pos:pos + 16], decrypt_key)
            if j > 0:
                prev = base + 0xB0 + j
                buf[pos:pos + 16] = xor_bytes(buf[pos:pos + 16], buf[prev:prev + 16])
            buf[pos:pos + 16] = aes_encrypt(buf[pos:pos + 16], encrypt_key)

        region_out = base + 0xE0
        region_in = base + 0x38
        tag = encrypt_region(c[:16], buf[region_in:region_in + 0xA8], 0xA8)
        buf[region_out:region_out + 16] = tag

    return um2(fuse_bytes, predata, mi, out)


def um2(fuse_bytes, predata, mi, out):
    seed_key = bytes([
        0x9F, 0x46, 0xF9, 0xFC, 0xFA, 0xB2, 0xAD, 0x05,
        0x69, 0xF6, 0x88, 0xD8, 0x79, 0x4B, 0x92, 0xBA
    ])

    buf1 = predata[:12].ljust(16, b"\0")
    buf2 = bytes(buf1)

    for i in range(11):
        buf1 = aes_encrypt(buf1, seed_key)
        buf2 = aes_decrypt(buf2, seed_key)

    outbase = 0x48C
    idx_cnt = (((77 + 20) // 20) * 4 + ((77 + 20) // 20)) * 4

    entries = []
    for i in range(77):
        t = int.from_bytes(mi[i * 8:i * 8 + 4], "little")
        m = int.from_bytes(mi[i * 8 + 4:i * 8 + 8], "little")
        entries.append((t, m))

    key_values = {}
    return um2_finalize(fuse_bytes, buf1, buf2, entries, idx_cnt, out, outbase)


def um2_finalize(fuse_bytes, buf1, buf2, entries, idx_cnt, out, outbase):
    seed_key = bytes([
        0x9F, 0x46, 0xF9, 0xFC, 0xFA, 0xB2, 0xAD, 0x05,
        0x69, 0xF6, 0x88, 0xD8, 0x79, 0x4B, 0x92, 0xBA
    ])

    output = bytearray(out)
    param = bytearray(idx_cnt * 24 + 0x34)
    param[0:4] = ((((idx_cnt // 5) * 2) + (idx_cnt // 5)) * 2).to_bytes(4, "little")
    param[4:20] = buf1
    param[20:36] = buf2

    for i in range(idx_cnt):
        off = 0x24 + i * 8
        if i == 0:
            t, m = -1, 0x80000001
        elif i - 1 < len(entries):
            t, m = entries[i - 1]
        else:
            t, m = entries[0]
        param[off:off + 4] = (t & 0xFFFFFFFF).to_bytes(4, "little")
        param[off + 4:off + 8] = (m & 0xFFFFFFFF).to_bytes(4, "little")

    idx_end = 0x24 + idx_cnt * 8
    param[idx_end:idx_end + 16] = bytes(16)

    for i in range(77):
        t, m = entries[i]
        key = UMDKEYS.get((t & 0xFFFFFFFF, m & 0xFFFFFFFF), bytes(16))
        key_off = idx_end + 16 + i * 16
        param[key_off:key_off + 16] = key

    i = 78
    for j in range(i, idx_cnt):
        t, m = entries[0]
        key = UMDKEYS.get((t & 0xFFFFFFFF, m & 0xFFFFFFFF), bytes(16))
        key_off = idx_end + j * 16
        param[key_off:key_off + 16] = key

    for i in range(idx_cnt):
        if i == 0:
            continue
        key_off = idx_end + 16 + (i - 1) * 16
        param[key_off:key_off + 16] = aes_encrypt(param[key_off:key_off + 16], buf1)

    key_end = idx_end + idx_cnt * 16
    cmac_input = bytes(param[0x24:0x24 + idx_cnt * 24])
    cmac = encrypt_region(buf2, cmac_input, idx_cnt * 24)
    param[key_end:key_end + 16] = cmac

    tmp = generate_signcheck(fuse_bytes)
    tmp_key = tmp[0x20:0x30]
    tmp_block = tmp[0x10:0x20]
    for i in range(3):
        tmp_block = aes_encrypt(tmp_block, tmp_key)
    tmp[0x10:0x20] = tmp_block

    buf1 = aes_encrypt(param[4:20], tmp[0x10:0x20])
    param[4:20] = buf1
    param[20:36] = xor_bytes(param[20:36], buf1)
    param[20:36] = aes_encrypt(param[20:36], tmp[0x10:0x20])

    output[0x48C:0x48C + len(param)] = param
    return bytes(output)


def read_target(path):
    leaves = {}
    path = Path(path)
    if path.is_dir():
        for leaf in range(0x100, 0x108):
            for candidate in (path / f"0x{leaf:04X}.bin", path / "keys" / f"0x{leaf:04X}.bin"):
                if candidate.exists():
                    leaves[leaf] = candidate.read_bytes()
                    break
        for leaf in range(0x120, 0x128):
            for candidate in (path / f"0x{leaf:04X}.bin", path / "keys" / f"0x{leaf:04X}.bin"):
                if candidate.exists():
                    leaves[leaf] = candidate.read_bytes()
                    break
    elif path.suffix.lower() == ".zip":
        with ZipFile(path) as z:
            for name in z.namelist():
                match = re.search(r"(010[0-7]|012[0-7])\.bin$", name, re.I)
                if match:
                    leaves[int(match.group(1), 16)] = z.read(name)
    return leaves


def find_manifest(target):
    target = Path(target)
    if target.is_file():
        target = target.parent

    for directory in (target, *target.parents):
        for name in ("manifest.txt", "manifest"):
            candidate = directory / name
            if candidate.is_file():
                return candidate
        if directory == target.parents[-1]:
            break
    return None


def read_manifest_fuseid(target):
    manifest = find_manifest(target)
    if not manifest:
        return None
    text = manifest.read_text(errors="replace")
    match = re.search(r"(?im)^fuseid\s*=\s*(0x)?([0-9A-Fa-f]{16})", text)
    if match:
        return int(match.group(2), 16)
    return None


def live_region(leaves):
    primary = leaves.get(0x100)
    if primary and len(primary) >= 0x200:
        return primary[0xf5]
    mirror = leaves.get(0x120)
    if mirror and len(mirror) >= 0x200:
        return mirror[0xf5]
    return None


def candidate_list(predata, mi):
    pairs = [
        ("JAP_1_54398E06", "predata_JAP_1_54398E06", "mi_JAP_1_54398E06"),
        ("AM_1_1135060C", "predata_AM_1_1135060C", "mi_AM_1_1135060C"),
        ("EU_1_8AC48706", "predata_EU_1_8AC48706", "mi_EU_1_8AC48706"),
        ("AM_1_D7C2958D", "predata_AM_1_D7C2958D", "mi_AM_1_D7C2958D"),
        ("EU_1_4DA9840C", "predata_EU_1_4DA9840C", "mi_EU_1_4DA9840C"),
        ("JAP_2_90A8888E", "predata_JAP_2_90A8888E", "mi_JAP_2_90A8888E"),
        ("AM_2_57B41293", "predata_AM_2_57B41293", "mi_AM_2_57B41293"),
        ("EU_2_27A91195", "predata_EU_2_27A91195", "mi_EU_2_27A91195"),
        ("JAP_2_10A18814", "predata_JAP_2_10A18814", "mi_JAP_2_10A18814"),
        ("AM_2_AEA31495", "predata_AM_2_AEA31495", "mi_AM_2_AEA31495"),
        ("EU_2_PINK", "predata_EU_2_PINK", "mi_EU_2_PINK"),
        ("JAP_3_A1C6818E", "predata_JAP_3_A1C6818E", "mi_JAP_3_A1C6818E"),
        ("AM_3_4B330609", "predata_AM_3_4B330609", "mi_AM_3_4B330609"),
        ("EU_3_34D90F8D", "predata_EU_3_34D90F8D", "mi_EU_3_34D90F8D"),
        ("JAP_3_BAC69087", "predata_JAP_3_BAC69087", "mi_JAP_3_BAC69087"),
        ("AM_3_25AB118E", "predata_AM_3_25AB118E", "mi_AM_3_25AB118E"),
        ("EU_3_PLATA", "predata_EU_3_PLATA", "mi_EU_3_PLATA"),
        ("JAP_3_0DA18D0F", "predata_JAP_3_0DA18D0F", "mi_JAP_3_0DA18D0F"),
        ("AM_3_8D561422", "predata_AM_3_8D561422", "mi_AM_3_8D561422"),
        ("EU_3_1B478E18", "predata_EU_3_1B478E18", "mi_EU_3_1B478E18"),
        ("OC_3_9B76B2318809", "predata_OC_3_9B76B2318809", "mi_OC_3_9B76B2318809"),
        ("AM_3_A78FF5340C1D", "predata_AM_3_A78FF5340C1D", "mi_AM_3_A78FF5340C1D"),
        ("HK_3_290B4B149F0C", "predata_HK_3_290B4B149F0C", "mi_HK_3_290B4B149F0C"),
    ]
    return [(name, predata[pn], mi[mn]) for name, pn, mn in pairs]


def generated_difference(generated, leaves):
    differences = 0
    for i in range(8):
        candidate_leaf = generated[i * 0x200:(i + 1) * 0x200]
        primary = leaves.get(0x100 + i)
        mirror = leaves.get(0x120 + i)
        if primary:
            differences += sum(a != b for a, b in zip(candidate_leaf, primary))
        if mirror:
            differences += sum(a != b for a, b in zip(candidate_leaf, mirror))
    return differences


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--fuseid")
    parser.add_argument("--target")
    parser.add_argument("--target-root")
    parser.add_argument("--region-source", default="/home/brennen/Projects/PSP/psp-dynamic-libraries/idStorageRegen/include/region.h")
    parser.add_argument("--mi-source", default="/home/brennen/Projects/PSP/psp-dynamic-libraries/idStorageRegen/include/mi.h")
    parser.add_argument("--umdkeys-source", default="/home/brennen/Projects/PSP/psp-dynamic-libraries/idStorageRegen/src/idsregeneration.c")
    parser.add_argument("--best-output")
    parser.add_argument("--mutation", choices=("predata-region", "mi-region", "one-bit", "predata-tail"), nargs="?")
    parser.add_argument("--brute-fuseid-low48")
    args = parser.parse_args()

    if not args.target and not args.target_root:
        parser.error("provide --target or --target-root")

    fuseid = int(args.fuseid, 16) if args.fuseid else None
    predata = parse_arrays(Path(args.region_source))
    mi = parse_arrays(Path(args.mi_source))
    global UMDKEYS
    UMDKEYS = parse_umdkeys(Path(args.umdkeys_source))

    if args.target_root:
        root = Path(args.target_root)
        targets = []
        for directory in sorted(root.rglob("*")):
            if directory.is_dir():
                primary = directory / "0x0100.bin"
                mirror = directory / "0x0120.bin"
                if primary.is_file() and mirror.is_file():
                    targets.append(directory)

        print(f"FOUND {len(targets)} unpacked leaf sets")
        verifiable = 0
        for target in targets:
            target_fuseid = read_manifest_fuseid(target)
            if target_fuseid is None:
                target_fuseid = fuseid
            if target_fuseid is None:
                region = live_region(read_target(target))
                print(f"SKIP {target} region={region if region is not None else 'unknown'} fuseid=missing")
                continue

            verifiable += 1
            print(f"\nTARGET {target} region={live_region(read_target(target))} fuseid=0x{target_fuseid:016X}")
            command = [
                sys.executable,
                __file__,
                "--fuseid",
                f"0x{target_fuseid:016X}",
                "--target",
                str(target),
                "--region-source",
                args.region_source,
                "--mi-source",
                args.mi_source,
                "--umdkeys-source",
                args.umdkeys_source,
            ]
            if args.mutation:
                command.extend(["--mutation", args.mutation])
            import subprocess
            subprocess.run(command, check=False)

        print(f"\nVERIFIED_TARGETS {verifiable}")
        return 0

    leaves = read_target(args.target)

    if not leaves:
        print("No certificate leaves found", file=sys.stderr)
        return 1

    if args.brute_fuseid_low48:
        try:
            low48 = int(args.brute_fuseid_low48, 16) & ((1 << 48) - 1)
        except ValueError:
            parser.error("invalid 48-bit Fuse ID")

        name = "AM_2_57B41293"
        predata_bytes = predata["predata_AM_2_57B41293"]
        mi_bytes = mi["mi_AM_2_57B41293"]
        best = (1 << 30, None, None)
        exact = None

        print(f"BRUTE_LOW48 0x{low48:012X}")
        for high16 in range(0x10000):
            candidate_fuseid = (high16 << 48) | low48
            generated = gen_keys(create_ss(candidate_fuseid), predata_bytes, mi_bytes)
            difference = generated_difference(generated, leaves)
            if difference < best[0]:
                best = (difference, candidate_fuseid, generated)
                print(f"BEST {difference:4d} 0x{candidate_fuseid:016X}")
            if difference == 0:
                exact = (candidate_fuseid, generated)
                break

        if exact:
            print(f"EXACT 0x{exact[0]:016X}")
            if args.best_output:
                Path(args.best_output).write_bytes(exact[1])
        else:
            print(f"NO_EXACT best=0x{best[1]:016X} differences={best[0]}")
            if args.best_output:
                Path(args.best_output).write_bytes(best[2])
        return 0

    fuse_bytes = create_ss(fuseid)
    results = []
    best_generated = None
    best_name = None
    best_difference = None
    best_predata = None
    best_mi = None

    for name, predata_bytes, mi_bytes in candidate_list(predata, mi):
        target_region = leaves.get(0x100, b"\0"*512)
        target_region_byte = target_region[0xf5] if len(target_region) >= 0xF6 else None

        candidate_predata = predata_bytes
        candidate_mi = mi_bytes
        if target_region_byte is not None and target_region_byte > 5:
            candidate_predata = bytearray(predata_bytes)
            for offset in (0, 72, 256, 440, 624, 808):
                candidate_predata[offset + 5] = target_region_byte
            candidate_predata = bytes(candidate_predata)

        generated = gen_keys(fuse_bytes, candidate_predata, candidate_mi)
        differences = []
        leaf_distances = []
        for i in range(8):
            candidate_leaf = generated[i * 0x200:(i + 1) * 0x200]
            live_leaf = leaves.get(0x100 + i)
            if live_leaf:
                distance = sum(a != b for a, b in zip(candidate_leaf, live_leaf))
                differences.append(distance)
                leaf_distances.append((f"0x{0x100+i:04X}", distance))
            mirror_leaf = leaves.get(0x120 + i)
            if mirror_leaf:
                distance = sum(a != b for a, b in zip(candidate_leaf, mirror_leaf))
                differences.append(distance)
                leaf_distances.append((f"0x{0x120+i:04X}", distance))
        results.append((sum(differences), name, hashlib.sha256(generated).hexdigest()[:16]))
        if best_difference is None or sum(differences) < best_difference:
            best_difference = sum(differences)
            best_generated = generated
            best_name = name
            best_leaf_distances = leaf_distances
            best_predata = candidate_predata
            best_mi = candidate_mi

    results.sort()
    for difference, name, digest in results:
        print(f"{difference:4d} {name} generated={digest}")

    print(f"\nBEST {best_name} differences={best_difference}")
    for leaf, distance in best_leaf_distances:
        print(f"{leaf} {distance}")

    if args.mutation:
        mutation_results = []
        if args.mutation == "predata-region":
            offsets = (0, 72, 256, 440, 624, 808)
            for offset in offsets:
                for value in range(256):
                    changed = bytearray(best_predata)
                    changed[offset + 5] = value
                    generated = gen_keys(fuse_bytes, bytes(changed), best_mi)
                    difference = generated_difference(generated, leaves)
                    mutation_results.append((difference, "predata", offset + 5, value))
        elif args.mutation == "mi-region":
            for value in range(256):
                changed = bytearray(best_mi)
                changed[:4] = value.to_bytes(4, "little")
                generated = gen_keys(fuse_bytes, best_predata, bytes(changed))
                difference = generated_difference(generated, leaves)
                mutation_results.append((difference, "mi", 0, value))
        elif args.mutation == "one-bit":
            for offset in range(len(best_predata)):
                for bit in range(8):
                    changed = bytearray(best_predata)
                    changed[offset] ^= 1 << bit
                    generated = gen_keys(fuse_bytes, bytes(changed), best_mi)
                    difference = generated_difference(generated, leaves)
                    mutation_results.append((difference, "predata-bit", offset, bit))
            for offset in range(len(best_mi)):
                for bit in range(8):
                    changed = bytearray(best_mi)
                    changed[offset] ^= 1 << bit
                    generated = gen_keys(fuse_bytes, best_predata, bytes(changed))
                    difference = generated_difference(generated, leaves)
                    mutation_results.append((difference, "mi-bit", offset, bit))
        elif args.mutation == "predata-tail":
            candidate = bytearray(best_predata)
            candidate[:16] = bytes(candidate[:16])
            for offset in range(1144, 1160):
                for value in range(256):
                    changed = bytearray(candidate)
                    changed[offset] = value
                    generated = gen_keys(fuse_bytes, bytes(changed), best_mi)
                    difference = generated_difference(generated, leaves)
                    mutation_results.append((difference, "predata-tail", offset, value))

        mutation_results.sort()
        print("\nMUTATIONS")
        for difference, kind, offset, value in mutation_results[:30]:
            print(f"{difference:4d} {kind} offset=0x{offset:X} value=0x{value:02X}")

    if args.best_output:
        Path(args.best_output).write_bytes(best_generated)
        print(f"WROTE {args.best_output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
