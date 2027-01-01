/* R3DREAD.EXE: ask WHPR3D.SYS for the survey, show it, and save RADEON.TXT in
 * the current folder. KERNEL32 only, so that Windows 98 SE can run it. */
#include <windows.h>
#include "whpr3d.h"

struct out { HANDLE screen, file; int failed; };

static void put(HANDLE to, const char *text, struct out *out)
{
    DWORD length = (DWORD)lstrlenA(text), written = 0;
    if (!WriteFile(to, text, length, &written, NULL) || written != length)
        if (to == out->file) out->failed = 1;
}

static void line(void *context, const char *text)
{
    struct out *out = context;
    put(out->screen, text, out);
    put(out->screen, "\r\n", out);
    if (out->file == INVALID_HANDLE_VALUE) return;
    put(out->file, text, out);
    put(out->file, "\r\n", out);
}

void __cdecl start(void)
{
    static struct whpr3d_report report; /* starts as zeros: a wrong version */
    struct out out;
    DWORD got = 0;
    HANDLE driver;
    out.failed = 0;
    out.file = INVALID_HANDLE_VALUE;
    out.screen = GetStdHandle(STD_OUTPUT_HANDLE);
    driver = CreateFileA("\\\\.\\WHPR3D", GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (driver == INVALID_HANDLE_VALUE) {
        line(&out, GetLastError() == ERROR_ACCESS_DENIED
                       ? "Windows did not allow it. Use an administrator account."
                       : "WHPR3D is not running. Check \"WHP Radeon register reader\" in Device Manager.");
        ExitProcess(1);
    }
    if (!DeviceIoControl(driver, WHPR3D_CONTROL_SURVEY, NULL, 0, &report,
                         sizeof(report), &got, NULL) || got != sizeof(report)) {
        line(&out, "WHPR3D did not answer.");
        ExitProcess(1);
    }
    CloseHandle(driver);
    out.file = CreateFileA("RADEON.TXT", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    whpr3d_print(&report, line, &out);
    if (out.file == INVALID_HANDLE_VALUE || out.failed || !CloseHandle(out.file)) {
        out.file = INVALID_HANDLE_VALUE;
        line(&out, "RADEON.TXT could not be saved here.");
        ExitProcess(1);
    }
    out.file = INVALID_HANDLE_VALUE;
    line(&out, "Saved as RADEON.TXT.");
    ExitProcess(report.result == WHPR3D_OK ? 0 : 1);
}
