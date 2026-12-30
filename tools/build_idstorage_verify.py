#!/usr/bin/env python3

import shutil
import subprocess
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
PSP_LIB_ROOT = ROOT.parent.parent / "psp-dynamic-libraries"
SDK_INCLUDE = PSP_LIB_ROOT / "idStorageRegen" / "include"
AES_CORE = PSP_LIB_ROOT / "idStorageRegen" / "src" / "aes_core.c"
SOURCE = ROOT / "tools" / "idstorage_verify.c"
OUTPUT = ROOT / "tools" / "idstorage_verify"


def main():
    if not AES_CORE.exists():
        raise SystemExit(f"Missing AES core: {AES_CORE}")

    with tempfile.TemporaryDirectory(prefix="idstorage-verify-") as temp:
        temp = Path(temp)
        aes_core = temp / "aes_core.c"
        aes_core.write_text(AES_CORE.read_text())
        aes_core.write_text(
            aes_core.read_text()
            .replace("#include <pspsdk.h>\n", "")
            .replace("#include <pspkernel.h>\n", "")
            .replace(
                "#include \"aes_locl.h\"\n",
                "#include \"aes_locl.h\"\n"
                "typedef unsigned char u8;\n"
                "typedef unsigned int u32;\n",
                1,
            )
        )

        aes_header = temp / "aes.h"
        aes_header.write_text(
            (SDK_INCLUDE / "aes.h").read_text().replace(
                "unsigned long rd_key[4 *(AES_MAXNR + 1)]",
                "unsigned int rd_key[4 *(AES_MAXNR + 1)]",
            )
        )

        shutil.copy(SDK_INCLUDE / "aes_locl.h", temp / "aes_locl.h")
        shutil.copy(SDK_INCLUDE / "e_os2.h", temp / "e_os2.h")

        command = [
            "gcc",
            "-O2",
            "-I", str(temp),
            "-I", str(SDK_INCLUDE),
            str(aes_core),
            str(SOURCE),
            "-o", str(OUTPUT),
        ]
        subprocess.run(command, check=True)

    print(OUTPUT)


if __name__ == "__main__":
    main()
