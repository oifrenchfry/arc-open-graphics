# Contributing

Select a track when opening an issue or pull request:

* `vr/`: opt-in OpenXR userspace layer above an installed graphics driver.
* `driver/`: independent open A770 kernel/userspace driver development.
* `src/`: shared-resource and WDDM experiments using the installed driver.

Build with `scripts/build.ps1`; test the VR layer with `arc.ps1 -Track vr -Action
test`. The mock-runtime tests verify loader chaining, dispatch and lifetimes;
they do not establish that a real headset or application is fixed. Run the GPU
transport check separately on actual Intel hardware. Include meaningful tests for
changes to API dispatch, ownership, memory lifetimes and synchronization.

Prefer fixes to shared operations over executable-name-specific workarounds.
Keep optional behavior disabled by default. Preserve runtime errors and caller
chains, support multiple instances, and forward unhandled OpenXR entry points.
Document any change in Vulkan synchronization assumptions or performance cost.

Update `driver/status.json` only when the corresponding code and verification
exist. Do not report an unimplemented driver callback as successful, ship the
transport DLL as an ICD, or claim a complete driver based on userspace tests.

Original code is MIT. Retain upstream copyright and license notices. Clearly
identify the licensing of any kernel code imported from other projects.
See NOTICE.md for dependency boundaries. Funding changes must contain only public
receiving details and must keep DONATE.md and donations.json consistent. Never
commit wallet files, seeds or private keys, and never enable a payment destination
before the maintainer confirms its exact address, network and any required tag.
