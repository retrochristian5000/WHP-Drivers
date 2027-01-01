/* Install the Radeon register reader under Wine, ask it, and remove it again.
 *
 * Wine has its own separate version of the Windows driver system. It loads the
 * real INF, .SYS and .EXE, so a mistake shared by our driver and our simulated
 * kernel can show up here. It is still not Windows, and it has no PCI bus: the
 * right answer is "no Radeon found".
 *
 * Run in a folder that holds the built files and nothing valuable. */
#define _WIN32_WINNT 0x0500
#include <windows.h>
#include <initguid.h>
#include <newdev.h>
#include <setupapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

DEFINE_GUID(system_class, 0x4d36e97d, 0xe325, 0x11ce,
            0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18);
static int failures;

static void check(int ok, const char *what)
{
    if (!ok) { ++failures; printf("FAIL %s (error %lu)\n", what, GetLastError()); }
}

/* Run the program; give back what it saved, or an empty string. */
static const char *ask(void)
{
    static char text[16384];
    FILE *file;
    size_t got = 0;
    remove("RADEON.TXT");
    system("R3DREAD.EXE > nul");
    file = fopen("RADEON.TXT", "rb");
    if (file) { got = fread(text, 1, sizeof(text) - 1, file); fclose(file); }
    text[got] = 0;
    return text;
}

int main(void)
{
    static const char id[] = "*WHP0002\0";  /* a list, so it ends twice */
    HDEVINFO list = SetupDiCreateDeviceInfoList(&system_class, NULL);
    SP_DEVINFO_DATA device;
    char inf[MAX_PATH];
    BOOL restart = FALSE;
    int tries;
    memset(&device, 0, sizeof(device));
    device.cbSize = sizeof(device);
    GetFullPathNameA("WHPR3D.INF", sizeof(inf), inf, NULL);
    check(!*ask(), "answered before it was installed");
    check(SetupDiCreateDeviceInfoA(list, "WHPR3D", &system_class, NULL, NULL,
                                   DICD_GENERATE_ID, &device), "create device");
    check(SetupDiSetDeviceRegistryPropertyA(list, &device, SPDRP_HARDWAREID,
                                            (const BYTE *)id, sizeof(id)), "set ID");
    check(SetupDiCallClassInstaller(DIF_REGISTERDEVICE, list, &device), "register device");
    check(UpdateDriverForPlugAndPlayDevicesA(NULL, "*WHP0002", inf, 0, &restart),
          "install driver");
    for (tries = 0; tries < 20 && !*ask(); ++tries) Sleep(250);
    check(strstr(ask(), "STOPPED: no Radeon HD 6410D found.") != NULL, "driver's answer");
    check(SetupDiCallClassInstaller(DIF_REMOVE, list, &device), "remove device");
    Sleep(500);
    check(!*ask(), "answered after it was removed");
    printf("%s: register reader installed, asked and removed under Wine (NOT Windows)\n",
           failures ? "FAIL" : "PASS");
    return failures != 0;
}
