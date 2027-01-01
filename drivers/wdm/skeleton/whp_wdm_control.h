/* Optional part of the WDM skeleton: answer requests from programs.
 *
 * Compile driver.c with WHP_WDM_NAME set to a wide string, such as L"WHPR3D".
 * The device then has that name, a program can open \\.\WHPR3D, and every
 * control request reaches whp_wdm_control(). The name exists only while the
 * device is started. Only one such device can exist at a time.
 */
#ifndef WHP_WDM_CONTROL_H
#define WHP_WDM_CONTROL_H

/* "buffer" holds the program's input on entry and its answer afterwards.
 * "room" is how much answer fits. Runs only while the device is started, in
 * the calling program's thread. Returns an NTSTATUS. */
LONG whp_wdm_control(ULONG code, void *buffer, ULONG room, ULONG *used);

/* Returns 0 if this file was made for another Windows family. The driver then
 * refuses to load, before it has touched anything. */
int whp_wdm_right_windows(void);

#endif
