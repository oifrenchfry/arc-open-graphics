# Arc Open Graphics — project and dependency notices

Copyright (c) 2026 oifrenchfry and Arc Open Graphics contributors.

## Original project code

Original code, documentation and artwork in this repository are provided under
the [MIT License](LICENSE). This includes the OpenXR userspace layer, Windows
transport tools, independent kernel foundation, shared driver core, tests and
build scripts, except where a file carries a different upstream license notice.

The standard MIT permission and warranty terms are kept in `LICENSE`. This notice
adds project context and attribution; it does not add restrictions to those terms.
Keep the applicable copyright and permission notices with redistributed copies.

## Dependencies and reference implementations

| Component | Relationship to this project | License source |
| --- | --- | --- |
| Mesa / Intel ANV | Pinned source reference and intended userspace port; not linked into current binaries | [Mesa licensing](https://docs.mesa3d.org/license.html) and each source file's notice |
| Khronos Vulkan-Headers | Vulkan API declarations used for builds | [Upstream license](https://github.com/KhronosGroup/Vulkan-Headers/blob/main/LICENSE.md); relevant headers carry `Apache-2.0 OR MIT` |
| Khronos OpenXR headers | OpenXR API and loader negotiation declarations used for builds | [Header license notices](https://github.com/KhronosGroup/OpenXR-SDK/blob/main/include/openxr/openxr.h); relevant headers carry `Apache-2.0 OR MIT` |
| Microsoft Windows SDK / WDK | Compiler headers, system imports and driver support libraries | The license terms in the downloaded Microsoft packages |
| Linux i915 / Xe code and Intel hardware manuals | Research references for future independent implementation | Each referenced source's own license; no blanket relicensing by this repository |
| Intel GPU firmware and installed graphics driver | Separate dependencies where a track requires them | Their vendors' terms; not relicensed or distributed as original MIT project code |

Khronos headers retain The Khronos Group Inc.'s copyright notices. Dependency
revisions are recorded in [dependencies.json](dependencies.json). Downloaded source
and SDK/WDK packages are excluded from Git; their actual file/package notices remain
authoritative. Retain those notices when distributing applicable upstream material.

## Project identity and status

Arc Open Graphics is an independent community project, not an Intel, Valve, Meta,
Microsoft or Khronos product. Referencing those companies or technologies does not
imply affiliation or endorsement.

The driver and VR work is experimental. Current capabilities and verification are
documented in [driver/status.json](driver/status.json) and
[docs/VERIFIED.md](docs/VERIFIED.md). The MIT warranty disclaimer applies; a passing
build is not a claim of hardware compatibility, certification or production readiness.

## Optional support

Donations are voluntary and separate from the MIT license. Donating does not
change software permissions, confer ownership or purchase a guaranteed feature,
delivery date or support contract. See [DONATE.md](DONATE.md) for published funding
information and its current setup status.
