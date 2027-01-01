/* Kernel headers in the order Water needs, plus routines its wdm.h lacks. */
#ifndef WHP_WHPR3D_KERNEL_H
#define WHP_WHPR3D_KERNEL_H

#include <stdarg.h>
#include <ntstatus.h>
#define WIN32_NO_STATUS
#include <windef.h>
#include <winbase.h>
#include <winternl.h>
#include <ddk/wdm.h>

PVOID WINAPI MmMapIoSpace(PHYSICAL_ADDRESS address, ULONG bytes, ULONG cache_type);
void WINAPI MmUnmapIoSpace(PVOID address, ULONG bytes);
ULONG WINAPI HalGetBusDataByOffset(ULONG type, ULONG bus, ULONG slot,
                                   PVOID buffer, ULONG offset, ULONG length);

/* 1.10h and later is Windows 2000 and later; 98 is 1.00 and Me is 1.05. */
BOOLEAN WINAPI IoIsWdmVersionAvailable(UCHAR major, UCHAR minor);

#endif
