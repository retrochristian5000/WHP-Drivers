/* Stand-in for vmdisp9x.dll, so the real vmhal9x.dll can run without its VxD.
 * It counts calls, and says "not set" for every registry setting. */
#include <windows.h>

LONG stub_locks, stub_lowest, stub_notified;
void *stub_hda;

__declspec(dllexport) void stub_attach(void *hda) { stub_hda = hda; }
__declspec(dllexport) LONG stub_lock_count(void) { return stub_locks; }
__declspec(dllexport) LONG stub_lock_lowest(void) { return stub_lowest; }
__declspec(dllexport) void *FBHDA_setup(void) { return stub_hda; }
__declspec(dllexport) void FBHDA_access_begin(DWORD flags) { (void)flags; ++stub_locks; }
__declspec(dllexport) void FBHDA_access_end(DWORD flags)
{
    (void)flags;
    if (--stub_locks < stub_lowest) stub_lowest = stub_locks;
}
__declspec(dllexport) void FBHDA_access_rect(DWORD l, DWORD t, DWORD r, DWORD b)
{ (void)l; (void)t; (void)r; (void)b; ++stub_locks; }
__declspec(dllexport) BOOL FBHDA_swap(DWORD offset, DWORD flags)
{ (void)offset; (void)flags; return FALSE; }
__declspec(dllexport) BOOL FBHDA_page_modify(DWORD a, DWORD n, const BYTE *p)
{ (void)a; (void)n; (void)p; return FALSE; }
__declspec(dllexport) BOOL FBHDA_mode_query(DWORD i, void *m) { (void)i; (void)m; return FALSE; }
__declspec(dllexport) DWORD FBHDA_DD_surface_get(void *p) { (void)p; return 0; }
__declspec(dllexport) BOOL FBHDA_DD_surface_set(void *p, DWORD s, DWORD u)
{ (void)p; (void)s; (void)u; return TRUE; }
__declspec(dllexport) void FBHDA_DD_surface_delete(void *p) { (void)p; }
__declspec(dllexport) void FBHDA_DD_surface_modify(void *p) { (void)p; }
__declspec(dllexport) void FBHDA_DD_surface_watch(void *p) { (void)p; }
__declspec(dllexport) void FBHDA_DD_surface_notify(void *p) { (void)p; ++stub_notified; }
__declspec(dllexport) const char *vmhal_setup_str(const char *c, const char *n, BOOL empty)
{ (void)c; (void)n; return empty ? "" : NULL; }
__declspec(dllexport) DWORD vmhal_setup_dw(const char *c, const char *n)
{ (void)c; (void)n; return 0; }
