# IdStorage verify

Checks on the PC whether idStorageRegen (what DC10 uses) rebuilds an IdStorage
dump byte for byte. It compiles the library's real source, so no PSP is needed.
The dumps are only read.

## Requirements

- `python3`, `gcc` and the OpenSSL development package (`libssl-dev` or `openssl-devel`)
- [psp-dynamic-libraries](https://github.com/pspdev/psp-dynamic-libraries) checked
  out two folders above this repo, or `IDSREGEN=/path/to/idStorageRegen`

## Run it

From the repo root:

```sh
python3 tools/verify_idstorage.py ~/path/to/idstorages            # every dump in a collection
python3 tools/verify_idstorage.py ~/path/to/idstorages/ru/TA-097  # one dump, listing each different leaf
```

Add `--board TA-093v1` if a single dump's folder name has no `TA-xxx` in it, or
`--fuseid 0x...` to try a specific ID.

## A dump folder

- Leaves named `0x0100.bin`, `0x0044.bin` and so on, directly in the folder or in `keys/`
- The motherboard in the path, for example `ru/TA-097`
- The console's Fuse ID in a `fuseid.txt`

IDs are tried against each dump's certificate checksums, so a wrong or mistyped
one is never used. You can also pass one with `--fuseid`.

## Reading the result

- **UMD** is leaves `0x100`-`0x107` and `0x120`-`0x127`. `16/16` means a 1:1 regen.
- **ALL LEAVES** also counts per-unit data such as calibration and hardware
  settings, so it is normally short of the total even when UMD is exact.
- On PSP Go, DC10 writes leaves `0x48` and `0x200`-`0x241` itself, so the check
  reports them as `NOT_GENERATED`.
- A unit's UMD leaves only match if the library holds that unit's own data.
  A low number on another unit of the same board is expected.

The PC check does not replace a test on a real PSP.

## Other files

`verify_idstorage.py` runs the check and `idstorage_full.c` is its C half. The
remaining files are older experiments. Do not rely on `--pack-live`: it copies
the dump's own data, so zero differences proves nothing.
