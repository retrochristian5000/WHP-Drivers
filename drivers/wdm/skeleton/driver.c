/* WHP WDM skeleton: a function driver that starts, stops and unloads cleanly.
 *
 * It touches no hardware: no ports, memory, interrupts, DMA or PCI
 * configuration. Copy it to begin a sound, USB or similar driver, or link it
 * unchanged and add whp_wdm_control.h, as drivers/wdm/radeon does.
 * It is NOT a display driver; see documentation/wdm-skeleton.md.
 *
 * Rules kept here so that one file can run on Windows 98 SE and on NT:
 *   - Import only routines listed in ntoskrnl.def.
 *   - No remove-lock routines: Windows 98 SE exports only part of the set.
 *   - No floating point, MMX or SSE.
 */
#include <stdarg.h>
#include <ntstatus.h>
#define WIN32_NO_STATUS
#include <windef.h>
#include <winbase.h>
#include <winternl.h>
#include <ddk/wdm.h>

#include "pnp_core.h"
#ifdef WHP_WDM_NAME
#include "whp_wdm_control.h"
#endif

/* The kernels export the fastcall forms; WDM's IoCallDriver is a macro. */
NTSTATUS __fastcall IofCallDriver(DEVICE_OBJECT *device, IRP *irp);
void __fastcall IofCompleteRequest(IRP *irp, CCHAR boost);

/* Fail the build if the header stops matching 32-bit Windows kernels. */
typedef char whp_check_driver_object[sizeof(DRIVER_OBJECT) == 0xa8 ? 1 : -1];
typedef char whp_check_device_object[sizeof(DEVICE_OBJECT) == 0xb8 ? 1 : -1];
typedef char whp_check_irp[sizeof(IRP) == 0x70 ? 1 : -1];
typedef char whp_check_stack[sizeof(IO_STACK_LOCATION) == 0x24 ? 1 : -1];

struct whp_wdm_device {
    DEVICE_OBJECT *self;
    DEVICE_OBJECT *lower;
    struct whp_wdm_pnp pnp;
    volatile LONG requests; /* 1 for the device itself, +1 per active IRP */
    KEVENT idle;            /* set when requests reaches zero */
};

static void request_end(struct whp_wdm_device *dev)
{
    if (__sync_sub_and_fetch(&dev->requests, 1) == 0)
        KeSetEvent(&dev->idle, IO_NO_INCREMENT, FALSE);
}

static int request_begin(struct whp_wdm_device *dev)
{
    __sync_add_and_fetch(&dev->requests, 1);
    if (dev->pnp.state != WHP_WDM_REMOVED)
        return 1;
    request_end(dev);
    return 0;
}

#ifdef WHP_WDM_NAME
/* Counted strings, built here so that no routine has to be imported. */
static WCHAR device_name[] = L"\\Device\\" WHP_WDM_NAME;
static WCHAR link_name[] = L"\\DosDevices\\" WHP_WDM_NAME;
#define COUNTED(text) {sizeof(text) - sizeof(WCHAR), sizeof(text), text}
static UNICODE_STRING device_string = COUNTED(device_name);
static UNICODE_STRING link_string = COUNTED(link_name);
#define DEVICE_NAME (&device_string)
#else
#define DEVICE_NAME NULL
#endif

static NTSTATUS complete(IRP *irp, NTSTATUS status)
{
    irp->IoStatus.Status = status;
    IofCompleteRequest(irp, IO_NO_INCREMENT);
    return status;
}

static NTSTATUS pass_down(struct whp_wdm_device *dev, IRP *irp)
{
    IoSkipCurrentIrpStackLocation(irp);
    return IofCallDriver(dev->lower, irp);
}

static NTSTATUS WINAPI lower_done(DEVICE_OBJECT *device, IRP *irp, void *event)
{
    (void)device;
    (void)irp;
    KeSetEvent((KEVENT *)event, IO_NO_INCREMENT, FALSE);
    return STATUS_MORE_PROCESSING_REQUIRED; /* our dispatch owns it again */
}

/* For requests that lower drivers must finish before this one acts. */
static NTSTATUS pass_down_and_wait(struct whp_wdm_device *dev, IRP *irp)
{
    KEVENT done;

    KeInitializeEvent(&done, NotificationEvent, FALSE);
    IoCopyCurrentIrpStackLocationToNext(irp);
    IoSetCompletionRoutine(irp, lower_done, &done, TRUE, TRUE, TRUE);
    if (IofCallDriver(dev->lower, irp) == STATUS_PENDING)
        KeWaitForSingleObject(&done, Executive, KernelMode, FALSE, NULL);
    return irp->IoStatus.Status;
}

static NTSTATUS remove_device(struct whp_wdm_device *dev, IRP *irp)
{
    DEVICE_OBJECT *self = dev->self;
    DEVICE_OBJECT *lower = dev->lower;
    NTSTATUS status;

    whp_wdm_pnp_apply(&dev->pnp, WHP_WDM_EVENT_REMOVE);
    /* A real driver stops its hardware here. */
    request_end(dev); /* this IRP */
    request_end(dev); /* the device's own reference */
    KeWaitForSingleObject(&dev->idle, Executive, KernelMode, FALSE, NULL);

    irp->IoStatus.Status = STATUS_SUCCESS;
    status = pass_down(dev, irp);
#ifdef WHP_WDM_NAME
    IoDeleteSymbolicLink(&link_string);
#endif
    IoDetachDevice(lower);
    IoDeleteDevice(self);
    return status;
}

static NTSTATUS WINAPI dispatch_pnp(DEVICE_OBJECT *device, IRP *irp)
{
    struct whp_wdm_device *dev = device->DeviceExtension;
    enum whp_wdm_event event;
    NTSTATUS status;

    if (!request_begin(dev))
        return complete(irp, STATUS_DELETE_PENDING);

    switch (IoGetCurrentIrpStackLocation(irp)->MinorFunction) {
    case IRP_MN_START_DEVICE:
        status = pass_down_and_wait(dev, irp);
        /* A real driver claims its resources here, after the bus driver. */
        if (NT_SUCCESS(status) &&
            !whp_wdm_pnp_apply(&dev->pnp, WHP_WDM_EVENT_START))
            status = STATUS_INVALID_DEVICE_STATE;
        status = complete(irp, status);
        request_end(dev);
        return status;

    case IRP_MN_CANCEL_STOP_DEVICE:
    case IRP_MN_CANCEL_REMOVE_DEVICE:
        event = IoGetCurrentIrpStackLocation(irp)->MinorFunction ==
                IRP_MN_CANCEL_STOP_DEVICE ? WHP_WDM_EVENT_CANCEL_STOP
                                          : WHP_WDM_EVENT_CANCEL_REMOVE;
        irp->IoStatus.Status = STATUS_SUCCESS;
        status = pass_down_and_wait(dev, irp);
        whp_wdm_pnp_apply(&dev->pnp, event);
        status = complete(irp, status);
        request_end(dev);
        return status;

    case IRP_MN_REMOVE_DEVICE:
        return remove_device(dev, irp);

    case IRP_MN_QUERY_STOP_DEVICE:
        event = WHP_WDM_EVENT_QUERY_STOP;
        break;
    case IRP_MN_STOP_DEVICE:
        event = WHP_WDM_EVENT_STOP;
        break;
    case IRP_MN_QUERY_REMOVE_DEVICE:
        event = WHP_WDM_EVENT_QUERY_REMOVE;
        break;
    case IRP_MN_SURPRISE_REMOVAL:
        event = WHP_WDM_EVENT_SURPRISE_REMOVE;
        break;

    default:
        /* Not ours: leave the status exactly as it arrived. */
        status = pass_down(dev, irp);
        request_end(dev);
        return status;
    }

    if (!whp_wdm_pnp_apply(&dev->pnp, event)) {
        status = complete(irp, STATUS_INVALID_DEVICE_STATE);
    } else {
        irp->IoStatus.Status = STATUS_SUCCESS;
        status = pass_down(dev, irp);
    }
    request_end(dev);
    return status;
}

static NTSTATUS WINAPI dispatch_power(DEVICE_OBJECT *device, IRP *irp)
{
    struct whp_wdm_device *dev = device->DeviceExtension;
    NTSTATUS status;

    PoStartNextPowerIrp(irp);
    if (!request_begin(dev))
        return complete(irp, STATUS_DELETE_PENDING);
    IoSkipCurrentIrpStackLocation(irp);
    status = PoCallDriver(dev->lower, irp);
    request_end(dev);
    return status;
}

static NTSTATUS WINAPI dispatch_system_control(DEVICE_OBJECT *device, IRP *irp)
{
    struct whp_wdm_device *dev = device->DeviceExtension;
    NTSTATUS status;

    if (!request_begin(dev))
        return complete(irp, STATUS_DELETE_PENDING);
    status = pass_down(dev, irp);
    request_end(dev);
    return status;
}

static NTSTATUS WINAPI dispatch_open_close(DEVICE_OBJECT *device, IRP *irp)
{
    struct whp_wdm_device *dev = device->DeviceExtension;
    int opening = IoGetCurrentIrpStackLocation(irp)->MajorFunction ==
                  IRP_MJ_CREATE;

    irp->IoStatus.Information = 0;
    if (opening && !whp_wdm_pnp_accepts_io(&dev->pnp))
        return complete(irp, STATUS_DEVICE_NOT_READY);
    return complete(irp, STATUS_SUCCESS);
}

#ifdef WHP_WDM_NAME
static NTSTATUS WINAPI dispatch_control(DEVICE_OBJECT *device, IRP *irp)
{
    struct whp_wdm_device *dev = device->DeviceExtension;
    IO_STACK_LOCATION *slot = IoGetCurrentIrpStackLocation(irp);
    NTSTATUS status = STATUS_DEVICE_NOT_READY;
    ULONG used = 0;

    irp->IoStatus.Information = 0;
    if (!request_begin(dev))
        return complete(irp, STATUS_DELETE_PENDING);
    if (slot->Parameters.DeviceIoControl.IoControlCode & 3)
        status = STATUS_INVALID_DEVICE_REQUEST; /* copied buffers only */
    else if (whp_wdm_pnp_accepts_io(&dev->pnp))
        status = whp_wdm_control(slot->Parameters.DeviceIoControl.IoControlCode,
                                 irp->AssociatedIrp.SystemBuffer,
                                 slot->Parameters.DeviceIoControl.OutputBufferLength,
                                 &used);
    irp->IoStatus.Information = used;
    status = complete(irp, status);
    request_end(dev);
    return status;
}
#endif

static NTSTATUS WINAPI dispatch_unsupported(DEVICE_OBJECT *device, IRP *irp)
{
    (void)device;
    irp->IoStatus.Information = 0;
    return complete(irp, STATUS_INVALID_DEVICE_REQUEST);
}

static NTSTATUS WINAPI add_device(DRIVER_OBJECT *driver, DEVICE_OBJECT *physical)
{
    struct whp_wdm_device *dev;
    DEVICE_OBJECT *self;
    NTSTATUS status;

    status = IoCreateDevice(driver, sizeof(*dev), DEVICE_NAME, FILE_DEVICE_UNKNOWN,
                            0, FALSE, &self);
    if (!NT_SUCCESS(status))
        return status;

    dev = self->DeviceExtension;
    dev->self = self;
    dev->requests = 1;
    KeInitializeEvent(&dev->idle, NotificationEvent, FALSE);
    whp_wdm_pnp_init(&dev->pnp);
    dev->lower = IoAttachDeviceToDeviceStack(self, physical);
    if (!dev->lower) {
        IoDeleteDevice(self);
        return STATUS_NO_SUCH_DEVICE;
    }
#ifdef WHP_WDM_NAME
    status = IoCreateSymbolicLink(&link_string, &device_string);
    if (!NT_SUCCESS(status)) {
        IoDetachDevice(dev->lower);
        IoDeleteDevice(self);
        return status;
    }
#endif
    self->Flags |= dev->lower->Flags &
                   (DO_BUFFERED_IO | DO_DIRECT_IO | DO_POWER_PAGABLE);
    self->Flags &= ~DO_DEVICE_INITIALIZING;
    return STATUS_SUCCESS;
}

static void WINAPI unload(DRIVER_OBJECT *driver)
{
    (void)driver; /* every device was already removed */
}

NTSTATUS WINAPI DriverEntry(DRIVER_OBJECT *driver, UNICODE_STRING *registry_path)
{
    unsigned int i;

    (void)registry_path;
    for (i = 0; i <= IRP_MJ_MAXIMUM_FUNCTION; ++i)
        driver->MajorFunction[i] = dispatch_unsupported;
    driver->MajorFunction[IRP_MJ_CREATE] = dispatch_open_close;
    driver->MajorFunction[IRP_MJ_CLEANUP] = dispatch_open_close;
    driver->MajorFunction[IRP_MJ_CLOSE] = dispatch_open_close;
#ifdef WHP_WDM_NAME
    driver->MajorFunction[IRP_MJ_DEVICE_CONTROL] = dispatch_control;
#endif
    driver->MajorFunction[IRP_MJ_PNP] = dispatch_pnp;
    driver->MajorFunction[IRP_MJ_POWER] = dispatch_power;
    driver->MajorFunction[IRP_MJ_SYSTEM_CONTROL] = dispatch_system_control;
    driver->DriverExtension->AddDevice = add_device;
    driver->DriverUnload = unload;
    return STATUS_SUCCESS;
}
