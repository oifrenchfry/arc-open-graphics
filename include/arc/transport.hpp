// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#ifdef ARC_TRANSPORT_BUILD
#define ARC_API __declspec(dllexport)
#else
#define ARC_API __declspec(dllimport)
#endif

namespace arc {
struct Adapter {
    std::string name;
    uint32_t vendor_id = 0;
    uint32_t device_id = 0;
    uint64_t dedicated_memory = 0;
    uint32_t luid_low = 0;
    int32_t luid_high = 0;
};
struct Result {
    bool passed = false;
    bool unsupported = false;
    uint64_t checked_pixels = 0;
    std::string message;
};
struct WindowsBackendInfo {
    uint32_t wddm_version = 0;
    std::string d3d11_driver;
    bool device_created = false;
    std::string device_status;
};
ARC_API std::vector<Adapter> enumerate_adapters();
// Opens the real adapter through D3DKMT, queries its documented ABI, and creates
// then destroys a KMD device. Does not submit commands or vendor-private blobs.
ARC_API WindowsBackendInfo inspect_windows_backend(const Adapter& adapter);
// Real bidirectional D3D11 <-> Vulkan pixel verification through a shared NT handle.
// Uses the installed Vulkan ICD and KMD; this is NOT an ANV submission backend.
ARC_API Result test_stereo_interop(const Adapter& adapter, uint32_t frames);
}
