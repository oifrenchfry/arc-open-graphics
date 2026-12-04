/* SPDX-License-Identifier: MIT */
#ifndef ARC_ABI_H
#define ARC_ABI_H
#include <stdint.h>

/* Fixed-width, pointer-free ABI. All reserved input fields must be zero. */
#define ARC_ABI_MAJOR 1u
#define ARC_ABI_MINOR 0u
#define ARC_OP_QUERY_CAPABILITIES 1u
#define ARC_STAGE_BRINGUP 1u
#define ARC_STAGE_WDDM_CONTRACT_READY 2u
#define ARC_CAP_PCI_VALIDATION (UINT64_C(1) << 0)
#define ARC_CAP_RESOURCE_PLANNING (UINT64_C(1) << 1)
#define ARC_CAP_GPU_SUBMISSION (UINT64_C(1) << 32)

typedef struct ArcAbiHeader {
    uint32_t size;
    uint16_t major;
    uint16_t minor;
    uint32_t opcode;
    uint32_t flags;
    uint64_t request_id;
} ArcAbiHeader;

typedef struct ArcQueryCapabilities {
    ArcAbiHeader header;
    uint64_t software_capabilities;
    uint32_t vendor_id;
    uint32_t device_id;
    uint32_t implementation_stage;
    uint32_t reserved;
} ArcQueryCapabilities;

#if defined(__cplusplus)
static_assert(sizeof(ArcAbiHeader) == 24, "Arc ABI header layout changed");
static_assert(sizeof(ArcQueryCapabilities) == 48, "Arc ABI query layout changed");
#else
_Static_assert(sizeof(ArcAbiHeader) == 24, "Arc ABI header layout changed");
_Static_assert(sizeof(ArcQueryCapabilities) == 48, "Arc ABI query layout changed");
#endif
#endif
