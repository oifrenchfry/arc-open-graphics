# Verified milestone

Tested on the local Windows machine on December 3, 2026.

## Build

`scripts/build.ps1 -Test` compiled the native x64 application and transport DLL
using MSVC 14.50.35717, Microsoft Windows SDK package 10.0.28000.3231, and the
pinned official Khronos headers. Compilation completed without warnings.

## Hardware result

* Intel Arc A770, PCI vendor/device `8086:56a0`, 16258 MiB reported by DXGI.
* Installed graphics driver previously queried as `32.0.101.8864`.
* Documented D3DKMT queries report WDDM ABI `3200` (WDDM 3.2).
* Native D3DKMT adapter open and KMD device create/destroy succeeded.
* D3D11 and Vulkan selected the same adapter using its LUID.
* 32 frames completed through both D3D11 -> Vulkan and Vulkan -> D3D11.
* Two distinct 64x64 RGBA8 image layers were checked each direction each frame.
* All 524,288 pixels (2,097,152 component comparisons) matched within one UNORM
  quantization unit. Colors change each frame to detect stale output.
* No software rendering fallback was used.

This establishes only that the installed Intel driver supports this tested
sharing, ownership, and synchronization sequence. It does not establish that every
external-memory mode is correct or identify the BeamNG black-screen cause.

## Unfinished work

ANV is not compiled into these binaries. No Intel-private allocation/submit ABI,
ANV WDDM submission backend, Vulkan ICD, Win32 presentation, VR runtime integration,
or driver replacement has been implemented. No performance improvement or headset
fix has been demonstrated. See PORTING.md for the driver implementation boundary.

## Two-track repository update

The native `arc_vr_layer.dll` now builds against pinned official OpenXR headers.
Mock-runtime tests pass for loader negotiation, layer-chain preservation, multiple
instances, function dispatch, session/swapchain lifetimes, downstream results,
and failure cleanup. A child-process fixture verified argument quoting, inherited
layer settings and preservation of the parent's environment.

The complete CMake Release build also passed all four CTest checks: CLI help,
invalid CLI arguments, OpenXR layer contract, and VR launcher contract. This local
CMake check used the project-local SDK and ran outside the sandbox after MSVC's
program database manager failed during sandboxed compiler detection. The GitHub
workflow is configured; no hosted GitHub run has been performed from this chat.

The VR layer's experimental queue-serialization behavior and actual headset/game
compatibility have not been verified on a live OpenXR session. Mock-runtime success
is not headset compatibility evidence.

The full-driver track now explicitly targets an independent open WDDM KMD and open
userspace stack. Its unimplemented status is in `driver/status.json`; build/run
requests report unavailable instead of returning the existing-driver test harness.

## Independent kernel foundation

The driver track now builds a real unsigned Native AMD64 kernel image with the
official WDK 10.0.28000.3231. Kernel and shared-core compilation use warnings as
errors, and the image retains stack-cookie support. PE inspection checks its
architecture, Native subsystem, ASLR/NX flags and kernel-only imports.

The shared C core passes tests for A770 identity, 32/40/48/64-bit resource lengths,
translated/reordered BAR resources, overlapping/overflowing/undersized ranges,
fixed ABI layout/versioning, in-place/unaligned buffers and 10,000 deterministic
malformed-request mutations. These are host tests on synthetic input.
The current driver-core run passes 11,902 checks. The complete local CMake suite
passes all five tests, including the existing OpenXR and launcher regression tests.

DriverEntry deliberately refuses registration during bring-up. The kernel callbacks
have not been executed, the image has not been loaded or installed, and no hardware
initialization, firmware operation, GPU execution, rendering or VR fix is verified.
