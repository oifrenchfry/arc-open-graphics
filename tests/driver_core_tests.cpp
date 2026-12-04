// SPDX-License-Identifier: MIT
#include "../driver/core/arc_core.h"
#include <array>
#include <cstring>
#include <iostream>
#include <random>
#include <stdexcept>

namespace {
uint32_t checks = 0;
void check(bool condition, const char* message) {
    ++checks;
    if (!condition) throw std::runtime_error(message);
}
void write32(std::array<uint8_t, 64>& bytes, uint32_t offset, uint32_t value) {
    for (uint32_t i = 0; i < 4; ++i) bytes[offset + i] = static_cast<uint8_t>(value >> (8 * i));
}
std::array<uint8_t, 64> config() {
    std::array<uint8_t, 64> bytes{};
    write32(bytes, 0, 0x56a08086);
    bytes[8] = 8; bytes[11] = 3;
    // BAR0: 64-bit MMIO, BAR2: 64-bit prefetchable local-memory aperture.
    write32(bytes, 0x10, 0x80000004);
    write32(bytes, 0x18, 0x0000000c);
    write32(bytes, 0x1c, 4);
    return bytes;
}
ArcQueryCapabilities request() {
    ArcQueryCapabilities query{};
    query.header.size = sizeof(query);
    query.header.major = ARC_ABI_MAJOR;
    query.header.minor = ARC_ABI_MINOR;
    query.header.opcode = ARC_OP_QUERY_CAPABILITIES;
    query.header.request_id = UINT64_C(0x123456789abcdef0);
    return query;
}
void test_identity_and_resources() {
    uint64_t length = 0;
    check(ArcDecodeMemoryLength(0x1000000, 0, &length) == ArcCoreSuccess && length == 0x1000000, "32-bit memory length decoded incorrectly");
    check(ArcDecodeMemoryLength(0x4000000, 8, &length) == ArcCoreSuccess && length == UINT64_C(0x400000000), "40-bit ReBAR length decoded incorrectly");
    check(ArcDecodeMemoryLength(0x40000, 16, &length) == ArcCoreSuccess && length == UINT64_C(0x400000000), "48-bit ReBAR length decoded incorrectly");
    check(ArcDecodeMemoryLength(4, 32, &length) == ArcCoreSuccess && length == UINT64_C(0x400000000), "64-bit ReBAR length decoded incorrectly");
    check(ArcDecodeMemoryLength(0xffffffffu, 32, &length) == ArcCoreSuccess && length == UINT64_C(0xffffffff00000000), "Maximum memory length truncated");
    check(ArcDecodeMemoryLength(1, 64, &length) == ArcCoreInvalidInput, "Invalid shift accepted");
    check(ArcDecodeMemoryLength(0, 0, &length) == ArcCoreInvalidResources, "Zero memory descriptor length accepted");
    auto pci = config();
    ArcPciIdentity identity{};
    check(ArcReadPciIdentity(pci.data(), 64, &identity) == ArcCoreSuccess, "A770 identity rejected");
    check(identity.vendor_id == 0x8086 && identity.device_id == 0x56a0 && identity.revision == 8, "Identity decoded incorrectly");
    auto bad = pci; bad[2] = 0xa1;
    check(ArcReadPciIdentity(bad.data(), 64, &identity) == ArcCoreUnsupportedDevice, "A750 incorrectly claimed");
    bad = pci; bad[11] = 2;
    check(ArcReadPciIdentity(bad.data(), 64, &identity) == ArcCoreUnsupportedDevice, "Network PCI class accepted");
    bad = pci; bad[14] = 1;
    check(ArcReadPciIdentity(bad.data(), 64, &identity) == ArcCoreUnsupportedDevice, "Bridge header accepted");
    for (uint32_t size = 0; size < 64; ++size)
        check(ArcReadPciIdentity(pci.data(), size, &identity) == ArcCoreInvalidInput, "Truncated PCI header accepted");

    std::array<ArcMemoryResource, 2> resources{{
        {UINT64_C(0x400000000), UINT64_C(0x800000000), UINT64_C(0x400000000)},
        {UINT64_C(0x80000000), UINT64_C(0xa0000000), UINT64_C(0x1000000)}
    }};
    ArcResourcePlan plan{};
    check(ArcPlanResources(pci.data(), 64, resources.data(), 2, &plan) == ArcCoreSuccess, "Reordered/translated resources rejected");
    check(plan.registers.translated_start == UINT64_C(0xa0000000), "MMIO translation lost");
    check(plan.local_memory_aperture.length == UINT64_C(0x400000000), "16-GiB ReBAR length truncated");
    const auto unchanged = plan;
    auto invalid = resources;
    invalid[0].length = 0;
    check(ArcPlanResources(pci.data(), 64, invalid.data(), 2, &plan) == ArcCoreInvalidResources, "Zero-length range accepted");
    check(std::memcmp(&plan, &unchanged, sizeof(plan)) == 0, "Failed plan mutated output");
    invalid = resources; invalid[1].length = 4096;
    check(ArcPlanResources(pci.data(), 64, invalid.data(), 2, &plan) == ArcCoreInvalidResources, "Undersized DG2 register aperture accepted");
    invalid = resources; invalid[0].translated_start = UINT64_MAX - 4095;
    check(ArcPlanResources(pci.data(), 64, invalid.data(), 2, &plan) == ArcCoreInvalidResources, "Overflow accepted");
    invalid = resources; invalid[1].translated_start = invalid[0].translated_start;
    check(ArcPlanResources(pci.data(), 64, invalid.data(), 2, &plan) == ArcCoreInvalidResources, "Translated alias accepted");
    invalid = resources; invalid[0] = invalid[1];
    check(ArcPlanResources(pci.data(), 64, invalid.data(), 2, &plan) == ArcCoreInvalidResources, "Duplicate MMIO resource accepted");
    invalid = resources; invalid[0].bus_start += 4096;
    check(ArcPlanResources(pci.data(), 64, invalid.data(), 2, &plan) == ArcCoreInvalidResources, "Missing BAR2 resource accepted");
    check(ArcPlanResources(pci.data(), 64, resources.data(), 17, &plan) == ArcCoreInvalidInput, "Unbounded resource count accepted");
    bad = pci; bad[0x10] |= 1;
    check(ArcPlanResources(bad.data(), 64, resources.data(), 2, &plan) == ArcCoreInvalidResources, "I/O BAR accepted as MMIO");
    bad = pci; bad[0x18] &= ~8u;
    check(ArcPlanResources(bad.data(), 64, resources.data(), 2, &plan) == ArcCoreInvalidResources, "Non-prefetchable BAR2 accepted");
}
void test_abi() {
    auto query = request();
    ArcQueryCapabilities response{};
    check(ArcQuerySoftwareCapabilities(&query, sizeof(query), &response, sizeof(response), 0x8086, 0x56a0) == ArcCoreSuccess, "Valid capability request failed");
    check(response.header.request_id == query.header.request_id, "Request identity lost");
    check(response.implementation_stage == ARC_STAGE_BRINGUP, "Wrong stage");
    check((response.software_capabilities & ARC_CAP_GPU_SUBMISSION) == 0, "Unimplemented GPU submission advertised");
    check(ArcQuerySoftwareCapabilities(&query, sizeof(query), &query, sizeof(query), 0x8086, 0x56a0) == ArcCoreSuccess, "In-place request failed");
    for (uint32_t length = 0; length < sizeof(query); ++length) {
        query = request();
        std::memset(&response, 0x5a, sizeof(response));
        const auto before = response;
        check(ArcQuerySoftwareCapabilities(&query, length, &response, sizeof(response), 0x8086, 0x56a0) == ArcCoreInvalidInput, "Short ABI request accepted");
        check(std::memcmp(&before, &response, sizeof(response)) == 0, "Failure wrote ABI output");
    }
    query = request(); query.header.major++;
    check(ArcQuerySoftwareCapabilities(&query, sizeof(query), &response, sizeof(response), 0x8086, 0x56a0) == ArcCoreUnsupportedVersion, "Unknown ABI version accepted");
    query = request(); query.header.opcode++;
    check(ArcQuerySoftwareCapabilities(&query, sizeof(query), &response, sizeof(response), 0x8086, 0x56a0) == ArcCoreUnsupportedOperation, "Unknown opcode accepted");
    std::array<uint8_t, sizeof(query) + 1> unaligned{};
    query = request(); std::memcpy(unaligned.data() + 1, &query, sizeof(query));
    check(ArcQuerySoftwareCapabilities(unaligned.data() + 1, sizeof(query), unaligned.data() + 1, sizeof(query), 0x8086, 0x56a0) == ArcCoreSuccess, "Unaligned wire request failed");

    std::mt19937 random(0xa770);
    for (uint32_t i = 0; i < 10000; ++i) {
        auto mutation = request();
        auto* bytes = reinterpret_cast<uint8_t*>(&mutation);
        const auto position = random() % sizeof(mutation);
        bytes[position] ^= static_cast<uint8_t>((random() % 255) + 1);
        std::memset(&response, 0x5a, sizeof(response));
        const auto before = response;
        const auto result = ArcQuerySoftwareCapabilities(&mutation, sizeof(mutation), &response, sizeof(response), 0x8086, 0x56a0);
        if (result == ArcCoreSuccess) {
            check(response.header.request_id == mutation.header.request_id, "Mutated valid request ID lost");
            check((response.software_capabilities & ARC_CAP_GPU_SUBMISSION) == 0, "Mutation enabled unsupported GPU operation");
        } else check(std::memcmp(&before, &response, sizeof(response)) == 0, "Malformed request changed output");
    }
}
}
int main() {
    try {
        test_identity_and_resources();
        test_abi();
        std::cout << "PASS: " << checks << " driver-core checks; PCI identity, 64-bit/translated BAR resources, ABI boundary and malformed requests.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n'; return 1;
    }
}
