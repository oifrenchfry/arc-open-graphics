# Optional ANV-to-proprietary-KMD research

The full open-driver goal is specified in [driver/README.md](../driver/README.md).
It includes an independent kernel driver. This document preserves the earlier
proprietary-KMD approach as optional intermediate research only.

## Earlier experimental architecture

Windows Vulkan application -> ANV ICD DLL -> Windows transport/backend -> WDDM ->
installed Intel kernel-mode driver -> A770.

An eventual independent kernel driver is a separate project. For the first ANV
port, retain the existing Intel KMD and implement its userspace contract. A Linux
DRM driver cannot be turned into a Windows WDDM driver by changing its executable
format. Compiling Mesa's software renderers on Windows also does not enable Arc
hardware acceleration through ANV.

This direction has precedent in Collabora's RADV-on-Windows work, but AMD private
data structures are not an Intel interface and cannot be reused as one.

## Checked source revision

Mesa `8f279bbf29a75e420c8929521dec1698e8efa9bb`, fetched from the official repository.
Relevant files:

* `src/intel/vulkan/anv_kmd_backend.h`: backend callbacks.
* `src/intel/vulkan/anv_kmd_backend.c`: backend selection.
* `src/intel/vulkan/i915/` and `xe/`: existing DRM implementations.
* `src/intel/vulkan/meson.build`: Linux DRM dependencies and backend source lists.
* `src/intel/dev/`: device discovery and capabilities, also requiring Windows work.
* `src/intel/vulkan/anv_wsi.c` and `src/vulkan/wsi/`: presentation integration.

## Remaining port work

| ANV responsibility | Windows requirement | Current implementation |
| --- | --- | --- |
| Device discovery | DXGI/D3DKMT adapter info; Intel hardware description | DXGI enumeration, LUID matching, WDDM version/UMD query and KMD device creation in host; ANV discovery not ported |
| `gem_create`, `gem_close`, `gem_mmap` | WDDM allocations, residency, CPU mapping, Intel allocation metadata | Not implemented for ANV |
| `vm_bind`, `vm_bind_bo`, `vm_unbind_bo` | GPU virtual addresses, mapping, residency and sparse binding | Not implemented |
| `queue_exec_locked`, `queue_exec_async` | Contexts/hardware queues, Intel submission metadata and completion | Not implemented |
| Vulkan sync implementation | WDDM fences and shared synchronization objects | D3D11/Vulkan keyed-mutex interoperability exercised; no ANV sync backend |
| External images | Image allocation metadata, tiling, compatible format and lifetime | Installed-driver D3D11 NT-handle import tested |
| Win32 WSI | Swapchain presentation and GPU image sharing | Not implemented |
| ICD delivery | Vulkan loader entry points, dispatch, manifest and conformance | Not implemented |
| OpenXR/VR | Stereo swapchains, submission and pacing under runtimes | No VR compatibility claim |

The generic WDDM API is documented, but the Intel private-data blobs used by its
matched UMD/KMD pair have not been characterized here. Do not submit fabricated
private payloads, register this DLL as an ICD, replace system DLLs, or label an
unimplemented callback successful. The host DLL is a transport experiment, not a
drop-in substitute for `anv_kmd_backend`.

## Next driver milestone

Establish the Intel KMD contract for one buffer allocation, GPU address mapping,
queue/context creation, and completion fence. Prefer a documented vendor interface;
otherwise capture and characterize calls made by the existing Intel UMD, with
driver-version metadata. Then implement that backend and run a minimal ANV GPU
buffer operation before shaders, presentation, or OpenXR. Keep fixes general and
use games only as later regression cases.

## Sources

* [Official Mesa source](https://gitlab.freedesktop.org/mesa/mesa)
* [Intel graphics programming manuals](https://www.intel.com/content/www/us/en/docs/graphics-for-linux/developer-reference/1-0/overview.html)
* [Microsoft WDDM architecture](https://learn.microsoft.com/en-us/windows-hardware/drivers/display/windows-vista-and-later-display-driver-model-architecture)
* [Collabora: Cracking Windows Open: Porting RADV to WIN32](https://www.collabora.com/news-and-blog/news-and-events/cracking-windows-open-porting-radv-to-win32.html)
* [Khronos external memory and synchronization](https://docs.vulkan.org/guide/latest/extensions/external.html)
