// SPDX-License-Identifier: MIT
#include "arc/transport.hpp"
#include <charconv>
#include <cstring>
#include <exception>
#include <iomanip>
#include <iostream>
#include <string_view>

int main(int argc, char** argv) {
    uint32_t frames = 8;
    bool list_only = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--help") {
            std::cout << "Arc Windows Port: native graphics transport development host\n"
                         "Usage: arc-port [--list] [--frames 1..1000]\n"
                         "Uses the installed Intel Windows driver. Does not install an ICD.\n";
            return 0;
        }
        if (arg == "--list") { list_only = true; continue; }
        if (arg == "--frames" && i + 1 < argc) {
            const auto value = std::string_view(argv[++i]);
            const auto parsed = std::from_chars(value.data(), value.data() + value.size(), frames);
            if (parsed.ec == std::errc{} && parsed.ptr == value.data() + value.size()
                && frames >= 1 && frames <= 1000) continue;
        }
        std::cerr << "Invalid argument; use --help.\n";
        return 2;
    }
    try {
        std::cout << "Arc Windows Port - transport milestone (ANV port incomplete)\n";
        const auto adapters = arc::enumerate_adapters();
        const arc::Adapter* selected = nullptr;
        for (const auto& adapter : adapters) {
            std::cout << adapter.name << " | PCI " << std::hex << adapter.vendor_id
                      << ':' << adapter.device_id << std::dec << " | "
                      << adapter.dedicated_memory / (1024 * 1024) << " MiB\n";
            if (!selected && adapter.vendor_id == 0x8086 && adapter.dedicated_memory > 0)
                selected = &adapter;
        }
        if (list_only) return 0;
        if (!selected) {
            std::cerr << "No Intel adapter with dedicated memory found; no software fallback used.\n";
            return 3;
        }
        const auto backend = arc::inspect_windows_backend(*selected);
        std::cout << "WDDM ABI: " << backend.wddm_version << " | " << backend.device_status << '\n';
        std::cout << "Installed D3D11 UMD: " << backend.d3d11_driver << '\n';
        if (!backend.device_created) return 1;
        std::cout << "Testing " << selected->name << ": " << frames
                  << " frames, two distinct 64x64 eye layers, NT-handle sharing and keyed mutexes.\n";
        const auto result = arc::test_stereo_interop(*selected, frames);
        std::cout << (result.passed ? "PASS: " : result.unsupported ? "UNSUPPORTED: " : "FAIL: ")
                  << result.message << "\nVerified pixels: " << result.checked_pixels << '\n';
        return result.passed ? 0 : result.unsupported ? 3 : 1;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
