/* SPDX-License-Identifier: MIT */
#ifndef ARC_CORE_H
#define ARC_CORE_H
#include <stdint.h>
#include "../abi/arc_abi.h"

#ifdef __cplusplus
extern "C" {
#endif
#define ARC_PCI_VENDOR_INTEL 0x8086u
#define ARC_PCI_DEVICE_A770 0x56a0u
#define ARC_MAX_MEMORY_RESOURCES 16u

typedef enum ArcCoreStatus {
    ArcCoreSuccess = 0,
    ArcCoreInvalidInput = 1,
    ArcCoreUnsupportedDevice = 2,
    ArcCoreUnsupportedVersion = 3,
    ArcCoreUnsupportedOperation = 4,
    ArcCoreInvalidResources = 5
} ArcCoreStatus;

typedef struct ArcPciIdentity {
    uint16_t vendor_id;
    uint16_t device_id;
    uint8_t revision;
    uint8_t reserved[3];
} ArcPciIdentity;

/* Bus and system addresses are separate: translated resources may be relocated. */
typedef struct ArcMemoryResource {
    uint64_t bus_start;
    uint64_t translated_start;
    uint64_t length;
} ArcMemoryResource;

typedef struct ArcResourcePlan {
    ArcPciIdentity identity;
    ArcMemoryResource registers;
    ArcMemoryResource local_memory_aperture;
} ArcResourcePlan;

ArcCoreStatus ArcReadPciIdentity(const void* config, uint32_t length, ArcPciIdentity* identity);
ArcCoreStatus ArcDecodeMemoryLength(uint32_t packed_length, uint32_t shift, uint64_t* length);
ArcCoreStatus ArcPlanResources(const void* config, uint32_t config_length,
    const ArcMemoryResource* resources, uint32_t count, ArcResourcePlan* plan);
ArcCoreStatus ArcQuerySoftwareCapabilities(const void* request, uint32_t request_length,
    void* response, uint32_t response_length, uint16_t vendor_id, uint16_t device_id);
#ifdef __cplusplus
}
#endif
#endif
