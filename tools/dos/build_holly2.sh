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
as_version=$("$assembler" --version) || {
    printf '%s\n' "Holly2: selected assembler failed its version query" >&2
    exit 1
}
case "$as_version" in
    *"GNU assembler"*) ;;
    *) printf '%s\n' "Holly2: selected assembler is not GNU as" >&2; exit 1 ;;
esac
ld_version=$("$linker" --version) || {
    printf '%s\n' "Holly2: selected linker failed its version query" >&2
    exit 1
}
case "$ld_version" in
    *"GNU ld"*) ;;
    *) printf '%s\n' "Holly2: selected linker is not GNU ld" >&2; exit 1 ;;
esac
mkdir -p "$out"
work=$(mktemp -d "$out/.work.XXXXXX")
trap 'rm -rf "$work"' 0
trap 'exit 1' HUP INT TERM
# The actual input must be 32-bit x86 ELF, not merely a program with a
# GNU version banner. The target source declares .code16 and .arch i386.
layout="$root/tools/dos/dos-flat.ld"
"$assembler" --32 --fatal-warnings "$src/holly2.S" -o "$work/holly2.o"
"$linker" -m elf_i386 --fatal-warnings --defsym=__dos_origin=0 \
    -T "$layout" -o "$work/HOLLY2.SYS" "$work/holly2.o"
"$assembler" --32 --fatal-warnings "$src/hollyq.S" -o "$work/hollyq.o"
"$linker" -m elf_i386 --fatal-warnings --defsym=__dos_origin=0x100 \
    -T "$layout" -o "$work/HOLLYQ.COM" "$work/hollyq.o"
python3 "$root/tools/verify_dos_flat.py" sys "$work/holly2.o" "$work/HOLLY2.SYS"
python3 "$root/tools/verify_dos_flat.py" com "$work/hollyq.o" "$work/HOLLYQ.COM"
chmod 644 "$work/HOLLY2.SYS" "$work/HOLLYQ.COM"
mv "$work/HOLLY2.SYS" "$work/HOLLYQ.COM" "$out/"
printf '%s\n' "Built $out/HOLLY2.SYS and HOLLYQ.COM"
