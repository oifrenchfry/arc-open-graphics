# VR userspace layer

`XR_APILAYER_ARC_vr_compat` is an explicit OpenXR API layer for Windows x64. It runs
above your existing graphics driver and OpenXR runtime. ALVR still handles the
Quest connection; SteamVR can remain the OpenXR runtime.

## Run

Build from the repository with `./arc.ps1 -Track vr -Action build`, then:

```powershell
./arc.ps1 -Track vr -Action run -Application "C:\Games\YourOpenXRApp.exe"
./arc.ps1 -Track vr -Action run -Application "C:\Games\YourOpenXRApp.exe" -SerializeVulkan
```

For a binary release, extract the entire archive, retain its `out/` directory, and
use the same `run` command from that extracted root. Building requires the source
repository and dependencies, not just the binary release.

Use `-AppArgs @('-argument', 'value with spaces')` to pass application arguments.
`-LayerDirectory` can select a CMake build output directory instead of `out/`.
`-Wait` waits for the application to exit and reports an unsuccessful exit as
an error. Launching a wrapper that asks an already-running Steam process to start
the game may lose the child environment; launch the actual application executable
when testing this layer.

The launcher sets these variables only in the child process:

| Variable | Purpose |
| --- | --- |
| `XR_API_LAYER_PATH` | Adds the selected build directory for explicit-layer discovery |
| `XR_ENABLE_API_LAYERS` | Enables `XR_APILAYER_ARC_vr_compat` |
| `ARC_VR_LOG` | Per-launch log under the selected output directory's `logs/` |
| `ARC_VR_SERIALIZE_VULKAN` | `0` normally; `1` enables the experimental workaround |

Existing layer path/name variables are preserved and appended to. There are no
registry edits or system-wide activation, so no uninstall script is necessary.

## Implemented behavior

* OpenXR loader negotiation and per-instance dispatch.
* Session, swapchain, frame result and image-format/dimension tracing.
* Forwarding of unhandled functions and downstream result codes.
* Instance/session/swapchain bookkeeping and cleanup.
* Optional Vulkan `vkQueueWaitIdle` before `xrReleaseSwapchainImage`, using the
  session's actual Vulkan device, queue family and queue index.

The serialization mode assumes the application obeys OpenXR's Vulkan shared-queue
external synchronization requirements. It is a conservative timing workaround;
it adds a full queue wait and can substantially hurt frame time. It does not
repair image formats, missing extensions, ownership transfers, or driver internals.
For non-Vulkan sessions serialization is not applied; ordinary forwarding remains.

## Limitations and evidence

This is an OpenXR layer, not an OpenVR layer, ALVR encoder, compositor, runtime,
graphics driver, or standalone VR renderer. Applications that do not load OpenXR
will not load it. Some application loaders or launchers may ignore environment
overrides; confirm `Arc VR layer loaded` appears in the log before drawing conclusions.

Mock-runtime tests cover negotiation, chain preservation, multiple instances,
dispatch, lifetimes, error forwarding and failure cleanup. Launcher tests cover
argument quoting and process-only environment activation. A successful build/test
does not demonstrate a headset fix. Real headset behavior and the experimental
serialization mode must be measured separately and are not yet verified here.

## References

* [Khronos API-layer loading](https://github.com/KhronosGroup/OpenXR-SDK-Source/blob/main/specification/loader/api_layer.adoc)
* [OpenXR Vulkan graphics binding and synchronization](https://registry.khronos.org/OpenXR/specs/1.1/html/xrspec.html#XR_KHR_vulkan_enable2)
