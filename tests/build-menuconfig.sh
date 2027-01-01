#!/bin/sh
# Isolated build.sh frontend test: no LLVM bootstrap, network, or VxD build.
set -eu
root=$(CDPATH= cd "$(dirname "$0")/.." && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/whp-drivers-menu.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' 0
trap 'exit 1' 1 2 3 15
cp "$root/build.sh" "$tmp/build.sh"
cat > "$tmp/build" <<'MOCK'
#!/bin/sh
printf '%s\n' "$*" >> "$WHP_TEST_LOG"
MOCK
chmod +x "$tmp/build" "$tmp/build.sh"
export WHP_TEST_LOG="$tmp/log"
: > "$WHP_TEST_LOG"

"$tmp/build.sh" build
printf 'smoke\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1
printf '1\n2\ns\n' | "$tmp/build.sh" menuconfig >/dev/null
grep -qx 'WHP_DRIVER_PROFILE=vxd' "$tmp/.whpconfig"
grep -qx 'WHP_DRIVER_VXD_BACKEND=openwatcom' "$tmp/.whpconfig"
"$tmp/build.sh" build
printf 'smoke\nwatcom-smoke-vxd\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1
"$tmp/build.sh" test
printf 'smoke\nwatcom-smoke-vxd\ninf-check\ntest-format\ntest-le\nwatcom-smoke-vxd\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1
WHP_DRIVER_PROFILE=radeon6410d "$tmp/build.sh" build
printf 'smoke\nwatcom-smoke-vxd\ninf-check\ntest-format\ntest-le\nwatcom-smoke-vxd\nsmoke-radeon6410d\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1

# New profile must use only the network smoke; all now includes network.
: > "$WHP_TEST_LOG"
WHP_DRIVER_PROFILE=rtl8111e "$tmp/build.sh" build
printf 'smoke-rtl8111e\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1
: > "$WHP_TEST_LOG"
WHP_DRIVER_PROFILE=all "$tmp/build.sh" build
printf 'smoke\ntest-format\ntest-le\nwatcom-smoke-vxd\nsmoke-radeon6410d\nsmoke-rtl8111e\nsmoke-hda\nsmoke-wdm\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1

# HDA is a separate profile. Fast tests never bootstrap LLVM or Watcom.
: > "$WHP_TEST_LOG"
WHP_DRIVER_PROFILE=hda "$tmp/build.sh" build
printf 'smoke-hda\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1
: > "$WHP_TEST_LOG"
WHP_DRIVER_PROFILE=hda "$tmp/build.sh" test-fast
printf 'test-hda-probe\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1
: > "$WHP_TEST_LOG"
WHP_DRIVER_PROFILE=hda "$tmp/build.sh" plan > "$tmp/hda-plan"
[ ! -s "$WHP_TEST_LOG" ] || exit 1
grep -Fx '  ./build smoke-hda' "$tmp/hda-plan" >/dev/null || exit 1

# WDM is a separate profile; its fast tests need no LLVM or Water checkout.
: > "$WHP_TEST_LOG"
WHP_DRIVER_PROFILE=wdm "$tmp/build.sh" build
WHP_DRIVER_PROFILE=wdm "$tmp/build.sh" test
WHP_DRIVER_PROFILE=wdm "$tmp/build.sh" test-fast
printf 'smoke-wdm\nsmoke-wdm\ntest-wdm\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1

# Brother profile stays portable: Linux runs synthetic tests; macOS additionally
# builds the read-only native IOKit tool. Mock uname to verify both dispatch paths.
mkdir -p "$tmp/fake-bin"
cat > "$tmp/fake-bin/uname" <<'UNAME'
#!/bin/sh
printf '%s\n' "${WHP_TEST_PLATFORM:-Linux}"
UNAME
chmod 700 "$tmp/fake-bin/uname"
: > "$WHP_TEST_LOG"
WHP_TEST_PLATFORM=Linux PATH="$tmp/fake-bin:$PATH" \
    WHP_DRIVER_PROFILE=brother-mfc290c "$tmp/build.sh" build
printf 'test-brother-mfc290c\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1
: > "$WHP_TEST_LOG"
WHP_TEST_PLATFORM=Darwin PATH="$tmp/fake-bin:$PATH" \
    WHP_DRIVER_PROFILE=brother-mfc290c "$tmp/build.sh" plan > "$tmp/brother-plan"
[ ! -s "$WHP_TEST_LOG" ] || exit 1
grep -Fx '  ./build test-brother-mfc290c' "$tmp/brother-plan" >/dev/null
grep -Fx '  ./build build-brother-mfc290c-macos' "$tmp/brother-plan" >/dev/null
WHP_TEST_PLATFORM=Darwin PATH="$tmp/fake-bin:$PATH" \
    WHP_DRIVER_PROFILE=brother-mfc290c "$tmp/build.sh" test
printf 'test-brother-mfc290c\nbuild-brother-mfc290c-macos\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1
: > "$WHP_TEST_LOG"
WHP_TEST_PLATFORM=Darwin PATH="$tmp/fake-bin:$PATH" \
    WHP_DRIVER_PROFILE=brother-mfc290c "$tmp/build.sh" test-fast
printf 'test-brother-mfc290c\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1

# The read-only macOS probe must receive its optional location hint verbatim.
# This tests dispatch only; it never accesses an actual USB device.
: > "$WHP_TEST_LOG"
"$tmp/build.sh" probe-brother-mfc290c-macos --location-hint 0x00120000
printf 'probe-brother-mfc290c-macos --location-hint 0x00120000\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1

# DOS is a separate opt-in profile; it must not force a toolchain bootstrap.
: > "$WHP_TEST_LOG"
WHP_DRIVER_PROFILE=dos-pci "$tmp/build.sh" build
printf 'dos-pci-build\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1
: > "$WHP_TEST_LOG"
WHP_DRIVER_PROFILE=dos-pci "$tmp/build.sh" test-fast
printf 'test-dos-version\ntest-dos-legacy-bios\ntest-fch-sata-identity\ntest-pci-piix3-ide\ntest-usb-pci-hci\ntest-hda-probe\ntest-pci95-bridge\ntest-amd12-pcie-topology\ntest-pci-dos-memory\ntest-pci95-bios-read\ntest-pci-config-registers\ntest-dos-acpi-scan\ntest-dos-vesa-report\ntest-dos-radeon\ntest-video-ports\ntest-probe-menu\ntest-dos-a20\ntest-dos-xms\ntest-dos-ems\ntest-dos-stacks\ntest-dos-memory-survey\ntest-rtl8111e-pci-snapshot\ntest-rtl8111e-dos-dma\ntest-dos-mz\ntest-dos-packages\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1
: > "$WHP_TEST_LOG"
WHP_DRIVER_PROFILE=dos-pci "$tmp/build.sh" plan > "$tmp/dos-plan"
[ ! -s "$WHP_TEST_LOG" ] || exit 1
grep -Fx '  ./build dos-pci-build' "$tmp/dos-plan" >/dev/null || exit 1

# Canonical DOS probe profile produces a broader executable while old
# configurations retain their existing dos-pci backend contract.
: > "$WHP_TEST_LOG"
WHP_DRIVER_PROFILE=dos-probe "$tmp/build.sh" build
printf 'dos-probe-build\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1
: > "$WHP_TEST_LOG"
WHP_DRIVER_PROFILE=dos-probe "$tmp/build.sh" test-fast
printf 'test-dos-version\ntest-dos-legacy-bios\ntest-fch-sata-identity\ntest-pci-piix3-ide\ntest-usb-pci-hci\ntest-hda-probe\ntest-pci95-bridge\ntest-amd12-pcie-topology\ntest-pci-dos-memory\ntest-pci95-bios-read\ntest-pci-config-registers\ntest-dos-acpi-scan\ntest-dos-vesa-report\ntest-dos-radeon\ntest-video-ports\ntest-probe-menu\ntest-dos-a20\ntest-dos-xms\ntest-dos-ems\ntest-dos-stacks\ntest-dos-memory-survey\ntest-rtl8111e-pci-snapshot\ntest-rtl8111e-dos-dma\ntest-dos-mz\ntest-dos-packages\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1
: > "$WHP_TEST_LOG"
WHP_DRIVER_PROFILE=dos-probe "$tmp/build.sh" plan > "$tmp/probe-plan"
[ ! -s "$WHP_TEST_LOG" ] || exit 1
grep -Fx '  ./build dos-probe-build' "$tmp/probe-plan" >/dev/null || exit 1


# Direct profile/bootstrap selection must preserve legacy numeric controls
# and avoid unexpected changes when the user enters an invalid value.
"$tmp/build.sh" profiles > "$tmp/profiles"
grep -F 'dos-probe        16-bit WHPPROBE.EXE' "$tmp/profiles" >/dev/null
grep -F 'all              Core ABI/VxD/Radeon/network/HDA/WDM smoke; excludes DOS and Brother' "$tmp/profiles" >/dev/null
"$tmp/build.sh" --help > "$tmp/help"
grep -F 'Discover and configure:' "$tmp/help" >/dev/null
grep -F 'Build and test:' "$tmp/help" >/dev/null
grep -F 'Explicit toolchain bootstrap:' "$tmp/help" >/dev/null
grep -F 'Cleanup (generated outputs only):' "$tmp/help" >/dev/null
if "$tmp/build.sh" profiles extra >/dev/null 2>&1; then
    printf '%s\n' 'profiles accepted unexpected arguments' >&2
    exit 1
fi

printf 'p\ndos-probe\nb\nopenwatcom\ns\n' | "$tmp/build.sh" menuconfig >/dev/null
grep -qx 'WHP_DRIVER_PROFILE=dos-probe' "$tmp/.whpconfig"
grep -qx 'WHP_DRIVER_BOOTSTRAP=openwatcom' "$tmp/.whpconfig"
printf 'p\nnonexistent\nb\non\ns\n' | "$tmp/build.sh" menuconfig >/dev/null 2>&1
grep -qx 'WHP_DRIVER_PROFILE=dos-probe' "$tmp/.whpconfig"
grep -qx 'WHP_DRIVER_BOOTSTRAP=openwatcom' "$tmp/.whpconfig"
: > "$WHP_TEST_LOG"
WHP_DRIVER_BOOTSTRAP=off "$tmp/build.sh" plan > "$tmp/named-plan"
[ ! -s "$WHP_TEST_LOG" ] || exit 1
grep -Fx '  ./build dos-probe-build' "$tmp/named-plan" >/dev/null

cp "$tmp/.whpconfig" "$tmp/expected-config"
printf '1\nq\n' | "$tmp/build.sh" menuconfig >/dev/null
cmp "$tmp/.whpconfig" "$tmp/expected-config" >/dev/null || exit 1
printf '4\n0\ns\n' | "$tmp/build.sh" menuconfig >/dev/null 2>&1
grep -qx 'WHP_DRIVER_JOBS=2' "$tmp/.whpconfig"

printf 'WHP_DRIVER_PROFILE=abi\nWHP_DRIVER_PROFILE=vxd\n' > "$tmp/.whpconfig"
if "$tmp/build.sh" config > /dev/null 2>&1; then
    printf '%s\n' 'duplicate config was accepted' >&2
    exit 1
fi
printf 'WHP_DRIVER_PROFILE=$(touch %s/injected)\n' "$tmp" > "$tmp/.whpconfig"
if "$tmp/build.sh" config > /dev/null 2>&1; then
    printf '%s\n' 'invalid config was accepted' >&2
    exit 1
fi
[ ! -e "$tmp/injected" ] || exit 1
# Independent toolchain bootstrap, with backwards-compatible "on" profile.
printf 'WHP_DRIVER_BOOTSTRAP=on\n' > "$tmp/.whpconfig"
"$tmp/build.sh" config | grep -q 'Tool bootstrap:  llvm'
: > "$WHP_TEST_LOG"
"$tmp/build.sh" build
printf 'bootstrap\nsmoke\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1

printf 'WHP_DRIVER_BOOTSTRAP=openwatcom\n' > "$tmp/.whpconfig"
: > "$WHP_TEST_LOG"
"$tmp/build.sh" build
printf 'bootstrap-watcom\nsmoke\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1

printf 'WHP_DRIVER_BOOTSTRAP=both\n' > "$tmp/.whpconfig"
: > "$WHP_TEST_LOG"
"$tmp/build.sh" build
printf 'bootstrap\nbootstrap-watcom\nsmoke\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1

: > "$WHP_TEST_LOG"
"$tmp/build.sh" bootstrap-all
printf 'bootstrap\nbootstrap-watcom\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1

printf 'WHP_DRIVER_BOOTSTRAP=off\n' > "$tmp/.whpconfig"
printf '3\n3\ns\n' | "$tmp/build.sh" menuconfig >/dev/null
grep -qx 'WHP_DRIVER_BOOTSTRAP=openwatcom' "$tmp/.whpconfig"

printf 'WHP_DRIVER_BOOTSTRAP=unrecognized\n' > "$tmp/.whpconfig"
if "$tmp/build.sh" config >/dev/null 2>&1; then
    printf '%s\n' 'invalid toolchain bootstrap option was accepted' >&2
    exit 1
fi

# New Win16/DDK header probes must remain opt-in pass-through targets.
printf 'WHP_DRIVER_BOOTSTRAP=off\n' > "$tmp/.whpconfig"
: > "$WHP_TEST_LOG"
"$tmp/build.sh" display-win16-check
"$tmp/build.sh" display-ddk-check
"$tmp/build.sh" minivdd-check
"$tmp/build.sh" inf-check
printf 'display-win16-check\ndisplay-ddk-check\nminivdd-check\ninf-check\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1

# Comparable QEMU/Water workflow commands are intentionally host-only
# dispatch: the fake backend must see exact order and NO duplicate tests.
: > "$WHP_TEST_LOG"
WHP_DRIVER_PROFILE=rtl8111e "$tmp/build.sh" test-fast
printf 'test-format\ninf-check\ntest-pci95-bridge\ntest-pci95-bios-read\ntest-rtl8111e-pci-snapshot\ntest-rtl8111e-dos-dma\ntest-rtl8111e-win98se-pnp\ntest-rtl8111e-ndis50-ethernet\ntest-dos-mz\ntest-ndis31-audit\ntest-ndis31-libs\ntest-ndis31-adapter\ntest-ndis31-llvm\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1
: > "$WHP_TEST_LOG"
WHP_DRIVER_PROFILE=rtl8111e "$tmp/build.sh" test
printf 'inf-check\ntest-format\ntest-le\ntest-pci95-bios-read\ntest-dos-mz\ntest-ndis31-audit\ntest-ndis31-libs\ntest-ndis31-adapter\ntest-ndis31-llvm\nsmoke-rtl8111e\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1
: > "$WHP_TEST_LOG"
WHP_DRIVER_PROFILE=radeon6410d "$tmp/build.sh" test-fast
printf 'test-format\ninf-check\ntest-common\ntest-radeon-3d\ntest-video-ports\ntest-win98se-display\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1
: > "$WHP_TEST_LOG"
WHP_DRIVER_PROFILE=all "$tmp/build.sh" test
printf 'inf-check\ntest-pci95-bios-read\ntest-dos-mz\ntest-ndis31-audit\ntest-ndis31-libs\ntest-ndis31-adapter\ntest-ndis31-llvm\nsmoke\ntest-format\ntest-le\nsmoke-vxd\nsmoke-radeon6410d\nsmoke-rtl8111e\nsmoke-hda\nsmoke-wdm\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1

# The read-only build plan and real backend execution share target order.
: > "$WHP_TEST_LOG"
WHP_DRIVER_PROFILE=all WHP_DRIVER_BOOTSTRAP=both \
    "$tmp/build.sh" plan > "$tmp/plan"
[ ! -s "$WHP_TEST_LOG" ] || exit 1
grep -Fx 'WHP-Drivers: selected build plan (all)' "$tmp/plan" >/dev/null
cat > "$tmp/expected-plan" <<'PLAN'
WHP-Drivers: selected build plan (all)
  ./build bootstrap
  ./build bootstrap-watcom
  ./build smoke
  ./build test-format
  ./build test-le
  ./build smoke-vxd
  ./build smoke-radeon6410d
  ./build smoke-rtl8111e
  ./build smoke-hda
  ./build smoke-wdm
PLAN
cmp "$tmp/plan" "$tmp/expected-plan" >/dev/null || exit 1
WHP_DRIVER_PROFILE=all WHP_DRIVER_BOOTSTRAP=both "$tmp/build.sh" build
sed -n '2,$s/^  \.\/build //p' "$tmp/expected-plan" > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1

# Incremental overrides auto-bootstrap for the invocation only;
# never overwrites the user's saved toolchain preference.
cp "$tmp/.whpconfig" "$tmp/expected-config"
: > "$WHP_TEST_LOG"
WHP_DRIVER_BOOTSTRAP=both "$tmp/build.sh" incremental
printf 'smoke\n' > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1
cmp "$tmp/.whpconfig" "$tmp/expected-config" >/dev/null || exit 1

# Cleanup is narrowly scoped; symlink and alternate build-tree paths fail.
mkdir -p "$tmp/.build/llvm-native/whp-tests"
touch "$tmp/.build/llvm-native/whp-tests/test-output"
touch "$tmp/.build/llvm-native/keep"
"$tmp/build.sh" clean-tests > /dev/null
[ ! -e "$tmp/.build/llvm-native/whp-tests" ] || exit 1
[ -f "$tmp/.build/llvm-native/keep" ] || exit 1
touch "$tmp/victim"
ln -s "$tmp/victim" "$tmp/.build/llvm-native/whp-tests"
if "$tmp/build.sh" clean-tests >/dev/null 2>&1; then
    printf '%s\n' 'clean-tests followed a symlink' >&2
    exit 1
fi
[ -f "$tmp/victim" ] || exit 1
rm "$tmp/.build/llvm-native/whp-tests"

# The canonical DOS probe cleanup and legacy alias share one safe output.
mkdir -p "$tmp/.build/dos-pci"
touch "$tmp/.build/dos-pci/WHPPROBE.EXE"
"$tmp/build.sh" clean-dos-probe >/dev/null
[ ! -e "$tmp/.build/dos-pci" ] || exit 1
[ -f "$tmp/.build/llvm-native/keep" ] || exit 1
mkdir -p "$tmp/.build/dos-pci"
touch "$tmp/.build/dos-pci/WHPPCI.EXE"
"$tmp/build.sh" clean-dos-pci >/dev/null
[ ! -e "$tmp/.build/dos-pci" ] || exit 1
ln -s "$tmp/victim" "$tmp/.build/dos-pci"
if "$tmp/build.sh" clean-dos-pci >/dev/null 2>&1; then
    printf '%s\n' 'DOS cleanup followed a symlink' >&2
    exit 1
fi
rm "$tmp/.build/dos-pci"

if WHP_LLVM_BUILD_DIR="$tmp/custom" "$tmp/build.sh" clean-tests >/dev/null 2>&1; then
    printf '%s\n' 'clean-tests accepted an external build tree' >&2
    exit 1
fi

# Refuse unexpected args and keep older backend pass-through unchanged.
if "$tmp/build.sh" plan extra >/dev/null 2>&1; then exit 1; fi
: > "$WHP_TEST_LOG"
"$tmp/build.sh" ndis31-link-inventory --lib "$tmp/ndis.lib"
printf 'ndis31-link-inventory --lib %s/ndis.lib\n' "$tmp" > "$tmp/expected"
cmp "$tmp/expected" "$WHP_TEST_LOG" >/dev/null || exit 1

printf '%s\n' 'WHP-Drivers: build.sh menuconfig regression checks passed'
