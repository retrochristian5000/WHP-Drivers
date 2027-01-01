# Radeon HD 6410D video under MS-DOS

This is an application-linked, 16-bit VBE display backend. The supplied
R6410.EXE exercises it from plain DOS. No CONFIG.SYS entry is needed.
Other programs must call the backend to use it. It does not install a
resident VESA replacement or enable Radeon acceleration.

## Build and check

```sh
./build test-dos-radeon
# With the pinned OpenWatcom release ready
./build dos-radeon-build
```

The executable is `.build/dos-radeon/R6410.EXE`. Keep WHPPROBE on
the same disk for diagnostics. At an ordinary MS-DOS prompt, run

```bat
WHPPROBE /D
WHPPROBE /V
R6410
```

R6410 checks for a shadowed AMD ATOM ROM and matching PCI BIOS VGA function
(1002:9644 or 1002:9645) with memory and I/O decoding enabled. These are
candidate IDs. A PCI match cannot prove which adapter drives a monitor.
It then queries up to 256 mode entries for a banked 640 by 480 RGB565 mode.
The mode number comes from the BIOS. A linear mode in WHPPROBE /V can
lack the banked window required here. DOS version numbers do not qualify
the adapter. DR-DOS and FreeDOS operation remains unverified.

## Optional picture test

Only use `R6410 /TEST` from plain DOS, starting on page zero of 80 by 25
color text mode 3. Avoid Windows DOS sessions and custom console drivers.
It changes the screen, overwrites video memory and waits for a key after
drawing white, yellow, cyan, green, magenta, red, blue and black bars.
If the picture is blank, press a key to return. The program attempts to
restore mode 3, the visible text and the cursor position, including after
a failed switch. Custom fonts, palettes and other pages are not saved.
A BIOS that hangs may require a reboot. Exit 0 means the requested
operations returned successfully, 1 means refusal or failure, and 2 means
the BIOS did not restore mode 3. Check the picture visually.

## Driver boundary

`drivers/display/radeon_hd_6410d/dos_video.[ch]` validates a 256-byte
[mode record](https://fd.lod.bz/rbil/interrup/video/104f01.html) and
writes bounded horizontal spans of RGB565 pixels. The caller supplies
[window selection](https://fd.lod.bz/rbil/interrup/video/104f05.html)
and a copy into window A at A000h. The window must fit 64 KiB and be
a whole number of granularity steps. Keep exclusive control of window A
while drawing and initialize the mode again after a mode change.
No linear address, PCI BAR, GPU register or custom timing is programmed.

The host regression runs the same entry point with simulated interrupts,
the shared synthetic ATOM ROM, padded rows and 64 KiB and 1 KiB windows.
It includes refusal and recovery paths. Real MS-DOS, the HP's ROM and
physical output have not been tested.
