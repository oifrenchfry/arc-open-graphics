/* SPDX-License-Identifier: MIT
 * Compile-only WDDM bring-up foundation. DriverEntry refuses to register this
 * incomplete miniport. There is no matching INF or installation command.
 */
#include <ntddk.h>
#include <dispmprt.h>
#include <initguid.h>
#include <wdmguid.h>
#include "../core/arc_core.h"

#define ARC_POOL_TAG 'gCrA'
typedef struct ArcAdapter {
    PDEVICE_OBJECT pdo;
    DXGKRNL_INTERFACE dxgk;
    ArcPciIdentity identity;
    ArcResourcePlan plan;
    BOOLEAN resources_valid;
} ArcAdapter;

DRIVER_INITIALIZE DriverEntry;
DXGKDDI_ADD_DEVICE ArcAddDevice;
DXGKDDI_START_DEVICE ArcStartDevice;
DXGKDDI_STOP_DEVICE ArcStopDevice;
DXGKDDI_REMOVE_DEVICE ArcRemoveDevice;
DXGKDDI_INTERRUPT_ROUTINE ArcInterrupt;
DXGKDDI_DPC_ROUTINE ArcDpc;
DXGKDDI_UNLOAD ArcUnload;
DXGKDDI_QUERYADAPTERINFO ArcQueryAdapterInfo;
DXGKDDI_ESCAPE ArcEscape;

#ifdef ALLOC_PRAGMA
#pragma alloc_text(INIT, DriverEntry)
#pragma alloc_text(PAGE, ArcAddDevice)
#pragma alloc_text(PAGE, ArcStartDevice)
#pragma alloc_text(PAGE, ArcStopDevice)
#pragma alloc_text(PAGE, ArcRemoveDevice)
#pragma alloc_text(PAGE, ArcUnload)
#pragma alloc_text(PAGE, ArcEscape)
#endif

static NTSTATUS ArcCoreToNt(ArcCoreStatus status) {
    switch (status) {
    case ArcCoreSuccess: return STATUS_SUCCESS;
    case ArcCoreUnsupportedDevice: return STATUS_NO_SUCH_DEVICE;
    case ArcCoreUnsupportedVersion: return STATUS_REVISION_MISMATCH;
    case ArcCoreUnsupportedOperation: return STATUS_NOT_SUPPORTED;
    default: return STATUS_INVALID_PARAMETER;
    }
}

/* Query a referenced bus interface. No PCI configuration writes are performed. */
static NTSTATUS ArcGetBusInterface(PDEVICE_OBJECT pdo, PBUS_INTERFACE_STANDARD bus) {
    KEVENT event;
    IO_STATUS_BLOCK io;
    PIRP irp;
    PIO_STACK_LOCATION stack;
    NTSTATUS status;
    /* Query the PCI PDO directly, avoiding a recursive PnP call through our own
       display function-device stack while StartDevice is executing. */
    PDEVICE_OBJECT target = pdo;
    ObReferenceObject(target);
    KeInitializeEvent(&event, NotificationEvent, FALSE);
    RtlZeroMemory(&io, sizeof(io));
    RtlZeroMemory(bus, sizeof(*bus));
    irp = IoBuildSynchronousFsdRequest(IRP_MJ_PNP, target, NULL, 0, NULL, &event, &io);
    if (!irp) { ObDereferenceObject(target); return STATUS_INSUFFICIENT_RESOURCES; }
    stack = IoGetNextIrpStackLocation(irp);
    stack->MinorFunction = IRP_MN_QUERY_INTERFACE;
    stack->Parameters.QueryInterface.InterfaceType = &GUID_BUS_INTERFACE_STANDARD;
    stack->Parameters.QueryInterface.Size = sizeof(*bus);
    stack->Parameters.QueryInterface.Version = 1;
    stack->Parameters.QueryInterface.Interface = (PINTERFACE)bus;
    stack->Parameters.QueryInterface.InterfaceSpecificData = NULL;
    irp->IoStatus.Status = STATUS_NOT_SUPPORTED;
    status = IoCallDriver(target, irp);
    if (status == STATUS_PENDING) {
        KeWaitForSingleObject(&event, Executive, KernelMode, FALSE, NULL);
        status = io.Status;
    }
    ObDereferenceObject(target);
    return status;
}

static NTSTATUS ArcResourceLength(const CM_PARTIAL_RESOURCE_DESCRIPTOR* resource, uint64_t* length) {
    if (resource->Type == CmResourceTypeMemory) return ArcCoreToNt(ArcDecodeMemoryLength(resource->u.Memory.Length, 0, length));
    if (resource->Type != CmResourceTypeMemoryLarge) return STATUS_NOT_SUPPORTED;
    switch (resource->Flags & CM_RESOURCE_MEMORY_LARGE) {
    case CM_RESOURCE_MEMORY_LARGE_40: return ArcCoreToNt(ArcDecodeMemoryLength(resource->u.Memory40.Length40, 8, length));
    case CM_RESOURCE_MEMORY_LARGE_48: return ArcCoreToNt(ArcDecodeMemoryLength(resource->u.Memory48.Length48, 16, length));
    case CM_RESOURCE_MEMORY_LARGE_64: return ArcCoreToNt(ArcDecodeMemoryLength(resource->u.Memory64.Length64, 32, length));
    default: return STATUS_INVALID_PARAMETER;
    }
}

static uint64_t ArcBarAddress(const UCHAR* config, ULONG index) {
    ULONG low, high = 0;
    RtlCopyMemory(&low, config + 0x10 + index * 4, sizeof(low));
    if (((low >> 1) & 3) == 2) RtlCopyMemory(&high, config + 0x14 + index * 4, sizeof(high));
    return ((uint64_t)high << 32) | (low & ~15u);
}

static NTSTATUS ArcDiscoverResources(ArcAdapter* adapter, const UCHAR* config, const DXGK_DEVICE_INFO* info) {
    BUS_INTERFACE_STANDARD bus;
    ArcMemoryResource resources[2] = {0};
    const PCM_RESOURCE_LIST list = info->TranslatedResourceList;
    uint64_t addresses[2];
    ULONG bar, item;
    NTSTATUS status;
    if (!list || list->Count != 1) return STATUS_NOT_SUPPORTED;
    if (list->List[0].PartialResourceList.Count > 64) return STATUS_INVALID_PARAMETER;
    addresses[0] = ArcBarAddress(config, 0);
    addresses[1] = ArcBarAddress(config, 2);
    status = ArcGetBusInterface(adapter->pdo, &bus);
    if (!NT_SUCCESS(status)) return status;
    if (!bus.TranslateBusAddress || !bus.InterfaceDereference || bus.Version < 1 || bus.Size < sizeof(bus)) {
        if (bus.InterfaceDereference) bus.InterfaceDereference(bus.Context);
        return STATUS_NOT_SUPPORTED;
    }
    for (bar = 0; bar < 2; ++bar) {
        PHYSICAL_ADDRESS source, translated;
        ULONG address_space = 0, matches = 0;
        source.QuadPart = addresses[bar];
        if (!bus.TranslateBusAddress(bus.Context, source, 1, &address_space, &translated) || address_space != 0) {
            status = STATUS_NOT_SUPPORTED; goto done;
        }
        for (item = 0; item < list->List[0].PartialResourceList.Count; ++item) {
            const CM_PARTIAL_RESOURCE_DESCRIPTOR* resource = &list->List[0].PartialResourceList.PartialDescriptors[item];
            uint64_t length;
            if (resource->Type != CmResourceTypeMemory && resource->Type != CmResourceTypeMemoryLarge) continue;
            if (resource->u.Memory.Start.QuadPart != translated.QuadPart) continue;
            status = ArcResourceLength(resource, &length);
            if (!NT_SUCCESS(status)) goto done;
            resources[bar].bus_start = addresses[bar];
            resources[bar].translated_start = (uint64_t)translated.QuadPart;
            resources[bar].length = length;
            ++matches;
        }
        if (matches != 1) { status = STATUS_DEVICE_CONFIGURATION_ERROR; goto done; }
        /* Verify translation at the far end too; reject non-linear windows. */
        if (resources[bar].length == 0 || resources[bar].length > UINT64_MAX - addresses[bar]
            || resources[bar].length > UINT64_MAX - resources[bar].translated_start) {
            status = STATUS_INVALID_PARAMETER; goto done;
        }
        source.QuadPart = addresses[bar] + resources[bar].length - 1;
        address_space = 0;
        if (!bus.TranslateBusAddress(bus.Context, source, 1, &address_space, &translated) || address_space != 0
            || (uint64_t)translated.QuadPart != resources[bar].translated_start + resources[bar].length - 1) {
            status = STATUS_NOT_SUPPORTED; goto done;
        }
    }
    status = ArcCoreToNt(ArcPlanResources(config, 64, resources, 2, &adapter->plan));
done:
    bus.InterfaceDereference(bus.Context);
    return status;
}

_Use_decl_annotations_
NTSTATUS ArcAddDevice(PDEVICE_OBJECT pdo, PVOID* context) {
    ArcAdapter* adapter;
    PAGED_CODE();
    if (!pdo || !context) return STATUS_INVALID_PARAMETER;
    *context = NULL;
    adapter = ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof(*adapter), ARC_POOL_TAG);
    if (!adapter) return STATUS_INSUFFICIENT_RESOURCES;
    adapter->pdo = pdo;
    *context = adapter;
    return STATUS_SUCCESS;
}

_Use_decl_annotations_
NTSTATUS ArcStartDevice(PVOID context, PDXGK_START_INFO start, PDXGKRNL_INTERFACE interface,
    PULONG sources, PULONG children) {
    ArcAdapter* adapter = context;
    DXGK_DEVICE_INFO info;
    UCHAR config[64] = {0};
    ULONG read = 0;
    SIZE_T copy_size;
    NTSTATUS status;
    PAGED_CODE();
    UNREFERENCED_PARAMETER(start);
    if (!adapter || !interface || !sources || !children) return STATUS_INVALID_PARAMETER;
    *sources = 0; *children = 0;
    adapter->resources_valid = FALSE;
    if (interface->Size < FIELD_OFFSET(DXGKRNL_INTERFACE, DxgkCbReadDeviceSpace) + sizeof(interface->DxgkCbReadDeviceSpace))
        return STATUS_INVALID_PARAMETER;
    RtlZeroMemory(&adapter->dxgk, sizeof(adapter->dxgk));
    copy_size = interface->Size < sizeof(adapter->dxgk) ? interface->Size : sizeof(adapter->dxgk);
    RtlCopyMemory(&adapter->dxgk, interface, copy_size);
    if (!adapter->dxgk.DxgkCbReadDeviceSpace || !adapter->dxgk.DxgkCbGetDeviceInformation) return STATUS_INVALID_PARAMETER;
    status = adapter->dxgk.DxgkCbReadDeviceSpace(adapter->dxgk.DeviceHandle, DXGK_WHICHSPACE_CONFIG, config, 0, sizeof(config), &read);
    if (!NT_SUCCESS(status)) return status;
    if (read != sizeof(config)) return STATUS_DEVICE_DATA_ERROR;
    status = ArcCoreToNt(ArcReadPciIdentity(config, sizeof(config), &adapter->identity));
    if (!NT_SUCCESS(status)) return status;
    RtlZeroMemory(&info, sizeof(info));
    status = adapter->dxgk.DxgkCbGetDeviceInformation(adapter->dxgk.DeviceHandle, &info);
    if (!NT_SUCCESS(status)) return status;
    status = ArcDiscoverResources(adapter, config, &info);
    if (!NT_SUCCESS(status)) return status;
    adapter->resources_valid = TRUE;
    /* Resource discovery is not hardware initialization. No registers are mapped
       or written, interrupts enabled, firmware loaded, or sources advertised. */
    return STATUS_NOT_SUPPORTED;
}

_Use_decl_annotations_
NTSTATUS ArcStopDevice(PVOID context) {
    ArcAdapter* adapter = context;
    PAGED_CODE();
    if (!adapter) return STATUS_INVALID_PARAMETER;
    adapter->resources_valid = FALSE;
    RtlZeroMemory(&adapter->plan, sizeof(adapter->plan));
    RtlZeroMemory(&adapter->dxgk, sizeof(adapter->dxgk));
    return STATUS_SUCCESS; /* Only software bookkeeping exists at this stage. */
}
_Use_decl_annotations_
NTSTATUS ArcRemoveDevice(PVOID context) {
    PAGED_CODE();
    if (!context) return STATUS_INVALID_PARAMETER;
    ExFreePoolWithTag(context, ARC_POOL_TAG);
    return STATUS_SUCCESS;
}
_Use_decl_annotations_
BOOLEAN ArcInterrupt(PVOID context, ULONG message) {
    UNREFERENCED_PARAMETER(context); UNREFERENCED_PARAMETER(message);
    return FALSE; /* No enabled hardware interrupts are owned by this milestone. */
}
_Use_decl_annotations_
VOID ArcDpc(PVOID context) { UNREFERENCED_PARAMETER(context); }
_Use_decl_annotations_
VOID ArcUnload(VOID) { PAGED_CODE(); }
_Use_decl_annotations_
NTSTATUS ArcQueryAdapterInfo(HANDLE context, CONST DXGKARG_QUERYADAPTERINFO* info) {
    UNREFERENCED_PARAMETER(context); UNREFERENCED_PARAMETER(info);
    return STATUS_NOT_SUPPORTED;
}
_Use_decl_annotations_
NTSTATUS ArcEscape(HANDLE context, CONST DXGKARG_ESCAPE* escape) {
    ArcAdapter* adapter = context;
    PAGED_CODE();
    if (!adapter || !escape || !escape->pPrivateDriverData || escape->Flags.Value != 0) return STATUS_INVALID_PARAMETER;
    return ArcCoreToNt(ArcQuerySoftwareCapabilities(escape->pPrivateDriverData, escape->PrivateDriverDataSize,
        escape->pPrivateDriverData, escape->PrivateDriverDataSize, adapter->identity.vendor_id, adapter->identity.device_id));
}

_Use_decl_annotations_
NTSTATUS DriverEntry(PDRIVER_OBJECT driver, PUNICODE_STRING registry_path) {
    ArcQueryCapabilities query = {0}, capabilities = {0};
    DRIVER_INITIALIZATION_DATA callbacks = {0};
    ArcCoreStatus status;
    PAGED_CODE();
    query.header.size = sizeof(query);
    query.header.major = ARC_ABI_MAJOR;
    query.header.minor = ARC_ABI_MINOR;
    query.header.opcode = ARC_OP_QUERY_CAPABILITIES;
    status = ArcQuerySoftwareCapabilities(&query, sizeof(query), &capabilities, sizeof(capabilities), 0x8086, 0x56a0);
    /* Never register an incomplete miniport. A signed .sys alone must not claim
       hardware readiness or replace the active display adapter. */
    if (status != ArcCoreSuccess || capabilities.implementation_stage < ARC_STAGE_WDDM_CONTRACT_READY) {
        DbgPrintEx(DPFLTR_IHVVIDEO_ID, DPFLTR_INFO_LEVEL, "ArcKmd: bring-up only; incomplete miniport registration refused.\n");
        return STATUS_NOT_SUPPORTED;
    }
    callbacks.Version = DXGKDDI_INTERFACE_VERSION_WDDM3_2;
    callbacks.DxgkDdiAddDevice = ArcAddDevice;
    callbacks.DxgkDdiStartDevice = ArcStartDevice;
    callbacks.DxgkDdiStopDevice = ArcStopDevice;
    callbacks.DxgkDdiRemoveDevice = ArcRemoveDevice;
    callbacks.DxgkDdiInterruptRoutine = ArcInterrupt;
    callbacks.DxgkDdiDpcRoutine = ArcDpc;
    callbacks.DxgkDdiUnload = ArcUnload;
    callbacks.DxgkDdiQueryAdapterInfo = ArcQueryAdapterInfo;
    callbacks.DxgkDdiEscape = ArcEscape;
    return DxgkInitialize(driver, registry_path, &callbacks);
}
