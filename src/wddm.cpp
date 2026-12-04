// SPDX-License-Identifier: MIT
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winternl.h>
#include <d3dkmthk.h>
#include "arc/transport.hpp"
#include <sstream>
#include <stdexcept>

namespace {
void nt_check(NTSTATUS status, const char* operation) {
    if (status < 0) {
        std::ostringstream error;
        error << operation << ": NTSTATUS 0x" << std::hex << static_cast<uint32_t>(status);
        throw std::runtime_error(error.str());
    }
}
struct AdapterHandle {
    D3DKMT_HANDLE value = 0;
    ~AdapterHandle() {
        if (value) {
            D3DKMT_CLOSEADAPTER close{};
            close.hAdapter = value;
            D3DKMTCloseAdapter(&close);
        }
    }
};
struct DeviceHandle {
    D3DKMT_HANDLE value = 0;
    ~DeviceHandle() {
        if (value) {
            D3DKMT_DESTROYDEVICE destroy{};
            destroy.hDevice = value;
            D3DKMTDestroyDevice(&destroy);
        }
    }
};
}

namespace arc {
WindowsBackendInfo inspect_windows_backend(const Adapter& adapter) {
    WindowsBackendInfo output;
    D3DKMT_OPENADAPTERFROMLUID open{};
    open.AdapterLuid = {adapter.luid_low, adapter.luid_high};
    nt_check(D3DKMTOpenAdapterFromLuid(&open), "D3DKMTOpenAdapterFromLuid");
    AdapterHandle handle{open.hAdapter};
    D3DKMT_DRIVERVERSION version{};
    D3DKMT_QUERYADAPTERINFO query{};
    query.hAdapter = handle.value;
    query.Type = KMTQAITYPE_DRIVERVERSION;
    query.pPrivateDriverData = &version;
    query.PrivateDriverDataSize = sizeof(version);
    nt_check(D3DKMTQueryAdapterInfo(&query), "Query WDDM version");
    output.wddm_version = static_cast<uint32_t>(version);

    D3DKMT_UMDFILENAMEINFO filename{};
    filename.Version = KMTUMDVERSION_DX11;
    query.Type = KMTQAITYPE_UMDRIVERNAME;
    query.pPrivateDriverData = &filename;
    query.PrivateDriverDataSize = sizeof(filename);
    if (D3DKMTQueryAdapterInfo(&query) >= 0) {
        filename.UmdFileName[MAX_PATH - 1] = L'\0';
        const int size = WideCharToMultiByte(CP_UTF8, 0, filename.UmdFileName, -1, nullptr, 0, nullptr, nullptr);
        if (size > 1) {
            output.d3d11_driver.resize(size);
            WideCharToMultiByte(CP_UTF8, 0, filename.UmdFileName, -1, output.d3d11_driver.data(), size, nullptr, nullptr);
            output.d3d11_driver.pop_back();
        }
    }
    D3DKMT_CREATEDEVICE create{};
    create.hAdapter = handle.value;
    const auto status = D3DKMTCreateDevice(&create);
    DeviceHandle device{status >= 0 ? create.hDevice : 0};
    output.device_created = status >= 0 && device.value != 0;
    if (output.device_created) output.device_status = "KMD device creation succeeded; no GPU commands submitted";
    else {
        std::ostringstream error;
        error << "KMD device creation failed: NTSTATUS 0x" << std::hex << static_cast<uint32_t>(status);
        output.device_status = error.str();
    }
    return output;
}
}
