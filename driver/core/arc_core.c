/* SPDX-License-Identifier: MIT */
#include "arc_core.h"

static void ArcCopyBytes(void* destination, const void* source, uint32_t size) {
    uint8_t* out = (uint8_t*)destination;
    const uint8_t* in = (const uint8_t*)source;
    uint32_t i;
    for (i = 0; i < size; ++i) out[i] = in[i];
}
static uint32_t ArcRead32(const uint8_t* bytes) {
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8)
        | ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}
static int ArcRangeValid(const ArcMemoryResource* resource) {
    return resource->length >= 4096 && (resource->length & 4095) == 0
        && resource->bus_start != 0 && resource->translated_start != 0
        && (resource->bus_start & 4095) == 0 && (resource->translated_start & 4095) == 0
        && resource->length <= UINT64_MAX - resource->bus_start
        && resource->length <= UINT64_MAX - resource->translated_start;
}
static int ArcRangesOverlap(uint64_t first, uint64_t first_size, uint64_t second, uint64_t second_size) {
    return first < second + second_size && second < first + first_size;
}
static ArcCoreStatus ArcReadMemoryBar(const uint8_t* config, uint32_t index, int prefetchable, uint64_t* address) {
    const uint32_t offset = 0x10u + index * 4u;
    const uint32_t low = ArcRead32(config + offset);
    const uint32_t type = (low >> 1) & 3u;
    if ((low & 1u) != 0 || (type != 0 && type != 2) || ((low >> 3) & 1u) != (uint32_t)prefetchable)
        return ArcCoreInvalidResources;
    *address = (uint64_t)(low & ~15u);
    if (type == 2) *address |= (uint64_t)ArcRead32(config + offset + 4) << 32;
    return *address ? ArcCoreSuccess : ArcCoreInvalidResources;
}

ArcCoreStatus ArcReadPciIdentity(const void* data, uint32_t length, ArcPciIdentity* output) {
    const uint8_t* config = (const uint8_t*)data;
    ArcPciIdentity identity = {0};
    if (!config || !output || length < 64) return ArcCoreInvalidInput;
    identity.vendor_id = (uint16_t)((uint16_t)config[0] | ((uint16_t)config[1] << 8));
    identity.device_id = (uint16_t)((uint16_t)config[2] | ((uint16_t)config[3] << 8));
    identity.revision = config[8];
    if (identity.vendor_id != ARC_PCI_VENDOR_INTEL || identity.device_id != ARC_PCI_DEVICE_A770)
        return ArcCoreUnsupportedDevice;
    /* PCI type-0 header, display controller class. No other board is claimed. */
    if ((config[14] & 0x7fu) != 0 || config[11] != 3) return ArcCoreUnsupportedDevice;
    ArcCopyBytes(output, &identity, sizeof(identity));
    return ArcCoreSuccess;
}

ArcCoreStatus ArcDecodeMemoryLength(uint32_t packed_length, uint32_t shift, uint64_t* length) {
    if (!length || (shift != 0 && shift != 8 && shift != 16 && shift != 32)) return ArcCoreInvalidInput;
    if (!packed_length) return ArcCoreInvalidResources;
    *length = (uint64_t)packed_length << shift;
    return ArcCoreSuccess;
}

ArcCoreStatus ArcPlanResources(const void* data, uint32_t config_length,
    const ArcMemoryResource* resources, uint32_t count, ArcResourcePlan* output) {
    ArcResourcePlan plan = {0};
    ArcCoreStatus status;
    uint64_t registers = 0, local_memory = 0;
    uint32_t i, j, register_matches = 0, memory_matches = 0;
    if (!output || !resources || count == 0 || count > ARC_MAX_MEMORY_RESOURCES) return ArcCoreInvalidInput;
    status = ArcReadPciIdentity(data, config_length, &plan.identity);
    if (status != ArcCoreSuccess) return status;
    /* Intel DG2 uses BAR0 for registers and BAR2 for the local-memory aperture.
       Lengths come from PnP resources; never probe by writing a live PCI BAR. */
    status = ArcReadMemoryBar((const uint8_t*)data, 0, 0, &registers);
    if (status != ArcCoreSuccess) return status;
    status = ArcReadMemoryBar((const uint8_t*)data, 2, 1, &local_memory);
    if (status != ArcCoreSuccess) return status;
    for (i = 0; i < count; ++i) {
        if (!ArcRangeValid(&resources[i])) return ArcCoreInvalidResources;
        for (j = 0; j < i; ++j) {
            if (ArcRangesOverlap(resources[i].bus_start, resources[i].length, resources[j].bus_start, resources[j].length)
                || ArcRangesOverlap(resources[i].translated_start, resources[i].length,
                    resources[j].translated_start, resources[j].length)) return ArcCoreInvalidResources;
        }
        if (resources[i].bus_start == registers) { plan.registers = resources[i]; ++register_matches; }
        if (resources[i].bus_start == local_memory) { plan.local_memory_aperture = resources[i]; ++memory_matches; }
    }
    if (register_matches != 1 || memory_matches != 1) return ArcCoreInvalidResources;
    /* DG2's root BAR0 includes registers and GGTT; the Xe reference requires
       at least 16 MiB. The BAR2 aperture is not a usable-VRAM size declaration. */
    if (plan.registers.length < UINT64_C(0x1000000)) return ArcCoreInvalidResources;
    ArcCopyBytes(output, &plan, sizeof(plan));
    return ArcCoreSuccess;
}

ArcCoreStatus ArcQuerySoftwareCapabilities(const void* input, uint32_t input_size,
    void* output, uint32_t output_size, uint16_t vendor, uint16_t device) {
    ArcQueryCapabilities request;
    ArcQueryCapabilities response = {0};
    if (!input || !output || input_size != sizeof(request) || output_size != sizeof(response)) return ArcCoreInvalidInput;
    /* Snapshot before validation; support unaligned wire buffers and in-place use. */
    ArcCopyBytes(&request, input, sizeof(request));
    if (request.header.size != sizeof(request) || request.header.flags || request.reserved
        || request.software_capabilities || request.vendor_id || request.device_id || request.implementation_stage)
        return ArcCoreInvalidInput;
    if (request.header.major != ARC_ABI_MAJOR || request.header.minor != ARC_ABI_MINOR) return ArcCoreUnsupportedVersion;
    if (request.header.opcode != ARC_OP_QUERY_CAPABILITIES) return ArcCoreUnsupportedOperation;
    if (vendor != ARC_PCI_VENDOR_INTEL || device != ARC_PCI_DEVICE_A770) return ArcCoreUnsupportedDevice;
    response.header = request.header;
    response.software_capabilities = ARC_CAP_PCI_VALIDATION | ARC_CAP_RESOURCE_PLANNING;
    response.vendor_id = vendor;
    response.device_id = device;
    response.implementation_stage = ARC_STAGE_BRINGUP;
    ArcCopyBytes(output, &response, sizeof(response));
    return ArcCoreSuccess;
}
