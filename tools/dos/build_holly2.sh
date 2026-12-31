#!/bin/sh
# Explicit standalone GNU ELF-to-flat DOS build; do not select Apple as/ld.
set -eu
root=$(CDPATH= cd "$(dirname "$0")/../.." && pwd)
src="$root/drivers/bus/holly2-dos"
out="$root/.build/holly2-dos"
case "$(uname -s)" in
    Linux) assembler=${WHP_DOS_AS:-as}; linker=${WHP_DOS_LD:-ld} ;;
    *) assembler=${WHP_DOS_AS:?Set WHP_DOS_AS to a GNU x86 ELF assembler}
       linker=${WHP_DOS_LD:?Set WHP_DOS_LD to a GNU x86 ELF linker} ;;
esac
case "$("$assembler" --version)" in
    *"GNU assembler"*) ;;
    *) printf '%s\n' "Holly2: selected assembler is not GNU as" >&2; exit 1 ;;
esac
case "$("$linker" --version)" in
    *"GNU ld"*) ;;
    *) printf '%s\n' "Holly2: selected linker is not GNU ld" >&2; exit 1 ;;
esac
mkdir -p "$out"
work=$(mktemp -d "$out/.work.XXXXXX")
trap 'rm -rf "$work"' 0
trap 'exit 1' HUP INT TERM
"$assembler" --32 "$src/holly2.S" -o "$work/holly2.o"
"$linker" -m elf_i386 -Ttext=0 --oformat=binary -o "$work/HOLLY2.SYS" "$work/holly2.o"
"$assembler" --32 "$src/hollyq.S" -o "$work/hollyq.o"
"$linker" -m elf_i386 -Ttext=0x100 --oformat=binary -o "$work/HOLLYQ.COM" "$work/hollyq.o"
python3 - "$work" <<'PY'
import pathlib, struct, sys
work = pathlib.Path(sys.argv[1])
driver = (work / "HOLLY2.SYS").read_bytes()
client = (work / "HOLLYQ.COM").read_bytes()
if not 18 < len(driver) <= 0xff00 or driver[:6] != b"\xff\xff\xff\xff\x00\xc8":
    raise SystemExit("Invalid DOS device header")
strategy, interrupt = struct.unpack_from("<HH", driver, 6)
if not (18 <= strategy < len(driver) and 18 <= interrupt < len(driver)):
    raise SystemExit("Invalid DOS device entry points")
if strategy == interrupt or driver[10:18] != b"WHPHLY2 ":
    raise SystemExit("Invalid DOS device name or entry points")
if not 0 < len(client) <= 0xff00 or client[:2] == b"MZ":
    raise SystemExit("Invalid flat COM image")
print(f"Holly2 flat driver: {len(driver)} bytes; query COM: {len(client)} bytes")
PY
chmod 644 "$work/HOLLY2.SYS" "$work/HOLLYQ.COM"
mv "$work/HOLLY2.SYS" "$work/HOLLYQ.COM" "$out/"
printf '%s\n' "Built $out/HOLLY2.SYS and HOLLYQ.COM"
