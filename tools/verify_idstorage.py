#!/usr/bin/env python3

import argparse
import os
import re
import subprocess
import tempfile
import sys
from pathlib import Path


REPO = Path(__file__).resolve().parent.parent
PSP_ROOT = REPO.parent.parent / "psp-dynamic-libraries"
REGEN = Path(os.environ.get("IDSREGEN") or PSP_ROOT / "idStorageRegen")
C_BUILD = REPO / "tools" / "build_idstorage_verify.py"
C_VERIFY = REPO / "tools" / "idstorage_verify"


def parse_arrays(path):
    text = path.read_text()
    arrays = {}
    for name, size, body in re.findall(
        r"u8\s+(\w+)\[(\d+)\]\s*=\s*\{(.*?)\};",
        text,
        re.S,
    ):
        values = bytes(int(value, 16) for value in re.findall(r"0x([0-9A-Fa-f]{1,2})", body))
        if len(values) == int(size):
            arrays[name] = values
    return arrays


def parse_umdkeys(path):
    text = path.read_text()
    table = text[text.find("UmdKey umdkeys"):]
    output = bytearray()
    count = 0
    pattern = re.compile(
        r"\{\s*(0x[0-9A-Fa-f]+)\s*,\s*(0x[0-9A-Fa-f]+)\s*,"
        r"\s*\{([^}]*)\}\s*\}",
        re.S,
    )
    for match in pattern.finditer(table):
        t = int(match.group(1), 16)
        m = int(match.group(2), 16)
        key = bytes(int(value, 16) for value in re.findall(r"0x([0-9A-Fa-f]{1,2})", match.group(3)))
        if len(key) == 16:
            output += t.to_bytes(4, "little")
            output += m.to_bytes(4, "little")
            output += key
            count += 1
    return output, count


def candidate_list(region, mi):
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
        ("AM_3_A78FF5340C1D", "predata_AM_3_A78FF5340C1D", "mi_AM_3_A78FF5340C1D"),
        ("EU_3_1B478E18", "predata_EU_3_1B478E18", "mi_EU_3_1B478E18"),
        ("KR_3_8453672A8817", "predata_KR_3_8453672A8817", "mi_KR_3_8453672A8817"),
        ("OC_3_9B76B2318809", "predata_OC_3_9B76B2318809", "mi_OC_3_9B76B2318809"),
        ("HK_3_26C2F515A614", "predata_HK_3_26C2F515A614", "mi_HK_3_26C2F515A614"),
        ("HK_3_290B4B149F0C", "predata_HK_3_290B4B149F0C", "mi_HK_3_290B4B149F0C"),
    ]
    return [(name, region[pn], mi[mn]) for name, pn, mn in pairs]


def infer_fuseid(live_dir):
    live_dir = Path(live_dir)
    folder_text = str(live_dir).lower()
    known = [
        ("am/ta-082", 0x590AF0B18D8B),
        ("eu/ta-081v2", 0x25300E7C11818),
        ("eu/ta-086", 0x2651D5EB01B99),
        ("jp/ta-092", 0xA585F6569F12),
        ("oc/ta-092", 0x9B76B2318809),
        ("kr/ta-088v1", 0x8453672A8817),
    ]
    for marker, fuseid in known:
        if marker in folder_text:
            return fuseid

    roots = [live_dir]
    roots.extend(live_dir.parents[:4])

    for root in roots:
        if not root.exists():
            continue
        for image in sorted(root.glob("*")):
            if image.is_file() and image.suffix.lower() in (".png", ".jpg", ".jpeg", ".bmp"):
                try:
                    result = subprocess.run(
                        ["tesseract", str(image), "stdout", "--psm", "6"],
                        stdout=subprocess.PIPE,
                        stderr=subprocess.PIPE,
                        text=True,
                        timeout=20,
                    )
                except (subprocess.TimeoutExpired, FileNotFoundError):
                    continue
                text = result.stdout
                match = re.search(
                    r"(?i)Fus(?:eI|eI|e1)d?\s*(?:0x)?([0-9A-Fa-f]{12,16})",
                    text,
                )
                if match:
                    return int(match.group(1), 16)
    return None


def region_from_live_dir(live_dir):
    leaf = Path(live_dir) / "0x0100.bin"
    if not leaf.exists():
        leaf = Path(live_dir) / "keys" / "0x0100.bin"
    if leaf.exists():
        data = leaf.read_bytes()
        if len(data) > 0xf5:
            return data[0xf5]
    return None


def read_leaf(live_dir, leaf):
    for directory in (Path(live_dir), Path(live_dir) / "keys"):
        path = directory / f"0x{leaf:04X}.bin"
        if path.exists():
            return path.read_bytes()
    return None


def build_full_regen(temp):
    stubs = (
        "pspsdk.h", "pspkernel.h", "pspsysmem_kernel.h", "pspsysevent.h",
        "psploadcore.h", "pspiofilemgr_kernel.h", "pspsyscon.h", "pspnand_driver.h",
        "pspidstorage.h", "pspdisplay_kernel.h", "systemctrl.h", "pspthreadman_kernel.h",
    )
    for stub in stubs:
        (temp / stub).write_text("")
    (temp / "aes.h").write_text("#include <openssl/aes.h>\n")

    binary = temp / "idstorage_full"
    subprocess.run([
        "gcc", "-O2", "-w",
        "-I", str(temp), "-I", str(REGEN / "include"), "-I", str(REGEN / "src"),
        str(REPO / "tools" / "idstorage_full.c"),
        "-o", str(binary), "-lcrypto",
    ], check=True)
    return binary


UMD_LEAVES = {f"0x{n:04X}.bin" for n in (*range(0x100, 0x108), *range(0x120, 0x128))}


class VerifyError(Exception):
    pass


def fuse_candidates(path):
    """Fuse IDs listed in any fuseid.txt inside path or up to three folders above it."""
    files = [parent / "fuseid.txt" for parent in path.parents[:3]]
    files += sorted(path.rglob("fuseid.txt"))
    ids = []
    for file in files:
        if file.is_file():
            found = re.findall(r"0[xX]([0-9A-Fa-f]{10,16})\b", file.read_text(errors="ignore"))
            ids += [int(value, 16) for value in found]
    return list(dict.fromkeys(ids))


def find_fuseid(binary, live_dir, candidates):
    certs = [read_leaf(live_dir, leaf) for leaf in (0x100, 0x101, 0x102)]
    if any(cert is None for cert in certs):
        return None
    with tempfile.NamedTemporaryFile() as file:
        file.write(b"".join(certs))
        file.flush()
        for fuseid in candidates:
            if subprocess.run([str(binary), "--check", hex(fuseid), file.name]).returncode == 0:
                return fuseid
    return None


def board_from_path(live_dir):
    match = re.search(r"TA-\d{3}(v\d)?", str(live_dir), re.I)
    return "TA-" + match.group(0)[3:].lower() if match else None


def regenerate(binary, board, fuseid, live_dir, output_dir):
    """Regenerate one dump's IdStorage and return (dump leaves, generated leaves)."""
    region = region_from_live_dir(live_dir)
    mac = read_leaf(live_dir, 0x44)
    if region is None or mac is None:
        raise VerifyError("The dump needs leaves 0x0100 (region) and 0x0044 (MAC)")
    # Leaf 0x0007 holds this unit's battery calibration; boards before TA-085 have none
    calibration = read_leaf(live_dir, 0x07) or bytes(512)

    output_dir.mkdir(parents=True, exist_ok=True)
    completed = subprocess.run([
        str(binary), board, str(region), hex(fuseid),
        calibration[0x10:0x18].hex(), mac[:6].hex(), str(output_dir),
    ], stderr=subprocess.PIPE, text=True)
    if completed.returncode:
        raise VerifyError(completed.stderr.strip())

    live = {}
    for directory in (live_dir / "keys", live_dir):
        for path in directory.glob("0x*.bin"):
            live[path.name] = path.read_bytes()
    generated = {path.name: path.read_bytes() for path in output_dir.glob("0x*.bin")}
    return live, generated


def verify_one(binary, args, live_dir, output_dir):
    board = args.board or board_from_path(live_dir)
    if board is None:
        raise SystemExit("Cannot tell the motherboard from the path: pass --board TA-xxx")

    candidates = [int(args.fuseid, 16)] if args.fuseid else fuse_candidates(live_dir)
    fuseid = find_fuseid(binary, live_dir, candidates)
    if fuseid is None:
        if args.fuseid:
            raise SystemExit(f"Fuse ID {args.fuseid} does not belong to this dump")
        raise SystemExit("No Fuse ID matches this dump: put it in a fuseid.txt beside it, or pass --fuseid")

    try:
        live, generated = regenerate(binary, board, fuseid, live_dir, output_dir)
    except VerifyError as error:
        raise SystemExit(str(error))

    print(f"{live_dir}: {board}, region {region_from_live_dir(live_dir)}, Fuse ID 0x{fuseid:X}")
    different = [name for name in sorted(live.keys() & generated.keys()) if live[name] != generated[name]]
    for name in different:
        count = sum(a != b for a, b in zip(live[name], generated[name]))
        print(f"DIFF {name} bytes={count}")
    for name in sorted(live.keys() - generated.keys()):
        print(f"NOT_GENERATED {name}")
    for name in sorted(generated.keys() - live.keys()):
        print(f"NOT_IN_DUMP {name}")
    print(f"IDENTICAL {len(live.keys() & generated.keys()) - len(different)} of {len(live)} dump leaves")
    umd = UMD_LEAVES & live.keys()
    print(f"UMD leaves: {len(umd - set(different))} of {len(umd)} identical")


def verify_all(binary, args, root, temp):
    dumps = sorted({leaf.parent.parent if leaf.parent.name == "keys" else leaf.parent
                    for leaf in root.rglob("0x0100.bin")})
    if not dumps:
        raise SystemExit(f"No IdStorage dumps under {root}")
    candidates = [int(args.fuseid, 16)] if args.fuseid else fuse_candidates(root)

    unknown = []
    exact = checked = 0
    print(f"{'DUMP':45} {'BOARD':9} {'REGION':6} {'UMD':7} ALL LEAVES")
    for number, live_dir in enumerate(dumps):
        name = str(live_dir.relative_to(root))
        fuseid = find_fuseid(binary, live_dir, candidates)
        if fuseid is None:
            unknown.append(name)
            continue
        board = board_from_path(live_dir)
        if board is None:
            print(f"{name:45} skipped: no TA-xxx in the folder name, verify it alone with --board")
            continue
        try:
            live, generated = regenerate(binary, board, fuseid, live_dir, temp / str(number))
        except VerifyError as error:
            print(f"{name:45} {board:9} {error}")
            continue
        same = {leaf for leaf in live.keys() & generated.keys() if live[leaf] == generated[leaf]}
        umd = UMD_LEAVES & live.keys()
        checked += 1
        exact += umd <= same
        umd_count = f"{len(umd & same)}/{len(umd)}"
        print(f"{name:45} {board:9} {region_from_live_dir(live_dir):<6} {umd_count:7} {len(same)}/{len(live)}")

    print(f"\n{exact} of {checked} regenerated dumps have identical UMD leaves")
    if unknown:
        print(f"No matching Fuse ID ({len(unknown)}): {', '.join(unknown)}")


def verify(args):
    target = args.dump or args.live_dir
    if not target:
        raise SystemExit("--full needs --live-dir")
    target = Path(target).expanduser().resolve()
    if not target.is_dir():
        raise SystemExit(f"Not a folder: {target}")

    with tempfile.TemporaryDirectory(prefix="idstorage-full-") as temp:
        temp = Path(temp)
        binary = build_full_regen(temp)
        if read_leaf(target, 0x100) is None:
            verify_all(binary, args, target, temp)
            return

        output_dir = Path(args.output_dir).resolve() if args.output_dir else temp / "out"
        if output_dir == target or target in output_dir.parents or output_dir in target.parents:
            raise SystemExit("--output-dir must be separate from the dump so it is never overwritten")
        verify_one(binary, args, target, output_dir)


def main():
    parser = argparse.ArgumentParser(description="Compare idStorageRegen output with IdStorage dumps; see README.md")
    parser.add_argument("dump", nargs="?", help="one dump folder, or a folder containing many")
    parser.add_argument("--full", action="store_true", help="same as giving the dump folder, using --live-dir")
    parser.add_argument("--board", help="motherboard of a single dump, e.g. TA-088v1")
    parser.add_argument("--fuseid")
    parser.add_argument("--live-dir")
    parser.add_argument("--target-root")
    parser.add_argument("--generated")
    parser.add_argument("--candidate")
    parser.add_argument("--output-dir")
    parser.add_argument("--pack-live", action="store_true")
    args = parser.parse_args()

    if args.full or args.dump:
        verify(args)
        return

    if args.target_root:
        root = Path(args.target_root)
        verifiable = 0
        skipped = 0
        for live_dir in sorted(root.rglob("*")):
            if not live_dir.is_dir():
                continue
            region = region_from_live_dir(live_dir)
            if region not in (3, 4, 5, 6, 9, 10):
                continue
            leaf = live_dir / "0x0100.bin"
            if not leaf.exists():
                leaf = live_dir / "keys" / "0x0100.bin"
            if not leaf.exists():
                continue
            fuseid = args.fuseid
            if fuseid is None:
                inferred = infer_fuseid(live_dir)
                if inferred is not None:
                    fuseid = f"0x{inferred:X}"
            if fuseid is None:
                skipped += 1
                continue
            verifiable += 1
            print(f"\nTARGET {live_dir} region={region} fuseid={fuseid}")
            subprocess.run([
                sys.executable,
                str(Path(__file__)),
                "--fuseid", fuseid,
                "--live-dir", str(live_dir),
            ], check=False)
        print(f"\nVERIFIED_TARGETS {verifiable} SKIPPED_NO_FUSEID {skipped}")
        return

    if args.live_dir and not args.fuseid:
        inferred = infer_fuseid(args.live_dir)
        if inferred is not None:
            args.fuseid = f"0x{inferred:X}"

    if not args.fuseid:
        raise SystemExit("Missing Fuse ID: pass --fuseid or place a PSP Ident screenshot beside --live-dir")

    subprocess.run(["python3", str(C_BUILD)], check=True)

    region = parse_arrays(REGEN / "include" / "region.h")
    mi = parse_arrays(REGEN / "include" / "mi.h")
    umdkeys, count = parse_umdkeys(REGEN / "src" / "idsregeneration.c")
    if count != 949:
        raise SystemExit(f"Expected 949 UMD keys (772 base + 77 Oceanic + 50 Korea + 50 Hong Kong), got {count}")


    with tempfile.TemporaryDirectory(prefix="idstorage-python-") as temp:
        temp = Path(temp)
        umdkeys_path = temp / "umdkeys.bin"
        umdkeys_path.write_bytes(umdkeys)

        if args.candidate:
            candidates = [(args.candidate, None, None)]
            for name, predata, mi_data in candidate_list(region, mi):
                if name == args.candidate:
                    candidates = [(name, predata, mi_data)]
                    break
        else:
            candidates = candidate_list(region, mi)

        if args.live_dir:
            live_region = region_from_live_dir(args.live_dir)
            if live_region in (3, 4, 5, 6, 9, 10):
                prefix = {"3": ("JAP_", "Japan"), "4": ("AM_", "America"), "5": ("EU_", "Europe"), "6": ("KR_", "Korea"), "9": ("OC_", "Oceania"), "10": ("HK_", "Hong Kong")}[str(live_region)]
                candidates = [(name, predata, mi_data) for name, predata, mi_data in candidates if name.startswith(prefix[0])]

        results = []
        for name, predata, mi_data in candidates:
            if predata is None:
                print(f"Unknown candidate: {args.candidate}")
                return 1
            predata_path = temp / f"{name}-predata.bin"
            mi_path = temp / f"{name}-mi.bin"
            predata_path.write_bytes(predata)
            mi_path.write_bytes(mi_data)
            output = temp / f"{name}-generated.bin"
            command = [
                str(C_VERIFY),
                "--predata", str(predata_path),
                "--mi", str(mi_path),
                "--umdkeys", str(umdkeys_path),
                "--fuseid", args.fuseid,
                "--generated", str(output),
            ]
            if args.live_dir:
                command += ["--live-dir", args.live_dir]
            if args.pack_live:
                command += ["--pack-live"]
            completed = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
            text = (completed.stdout + completed.stderr).strip()
            print(f"\n{name}\n{text}")
            if output.exists():
                results.append((name, output))

        if args.generated:
            if results:
                Path(args.generated).write_bytes(results[0][1].read_bytes())
        if args.output_dir:
            output_dir = Path(args.output_dir)
            output_dir.mkdir(parents=True, exist_ok=True)
            if results:
                generated = results[0][1].read_bytes()
                # Only --pack-live stores the mirrors separately; generation reuses the primaries.
                mirror_base = 0x1000 if args.pack_live else 0
                for i in range(8):
                    (output_dir / f"0x{0x100+i:04X}.bin").write_bytes(
                        generated[i * 512:(i + 1) * 512]
                    )
                    (output_dir / f"0x{0x120+i:04X}.bin").write_bytes(
                        generated[mirror_base + i * 512:mirror_base + (i + 1) * 512]
                    )


if __name__ == "__main__":
    main()
