<p align="center">
  <img src="docs/assets/hero.svg" alt="Arc Open Graphics — OpenXR today. Open drivers next." width="100%" />
</p>

<p align="center">
  <a href="https://github.com/oifrenchfry/arc-open-graphics/actions/workflows/build.yml"><img src="https://github.com/oifrenchfry/arc-open-graphics/actions/workflows/build.yml/badge.svg" alt="Windows build" /></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-69f3d8?style=flat-square&amp;labelColor=111827" alt="MIT license" /></a>
  <img src="https://img.shields.io/badge/platform-Windows_x64-47bfff?style=flat-square&amp;labelColor=111827" alt="Windows x64" />
  <img src="https://img.shields.io/badge/hardware-Intel_Arc_A770-9b9aff?style=flat-square&amp;labelColor=111827" alt="Intel Arc A770" />
</p>

<p align="center">
  <strong>A community effort to open the graphics stack.</strong><br />
  Run an experimental VR layer today. Help build an independent open driver for tomorrow.
</p>

<p align="center">
  <a href="#run-the-vr-layer">Quick start</a> &nbsp;·&nbsp;
  <a href="vr/README.md">VR guide</a> &nbsp;·&nbsp;
  <a href="driver/README.md">Driver roadmap</a> &nbsp;·&nbsp;
  <a href="CONTRIBUTING.md">Contribute</a> &nbsp;·&nbsp;
  <a href="https://github.com/oifrenchfry/arc-open-graphics/actions">Builds</a> &nbsp;·&nbsp;
  <a href="DONATE.md">Support</a>
</p>

---

## Two tracks. Choose your depth.

| **VR / Userspace** | **Driver / Full stack** |
| --- | --- |
| An opt-in OpenXR API layer for your existing Windows graphics setup. | An independent open WDDM kernel driver and open userspace graphics stack. |
| Session, swapchain and frame tracing. Experimental Vulkan synchronization workaround. | A770 initialization, GPU memory, queues, recovery, ANV integration and presentation. |
| **Alpha: builds and can be launched.** Uses the installed Intel driver. | **Bring-up: kernel shell compiles.** Hardware initialization and GPU execution remain ahead. |
| [Run the layer →](vr/README.md) | [Explore the driver project →](driver/README.md) |

> [!IMPORTANT]
> No headset/game fix or performance improvement is verified yet. The full driver is
> research-stage: there is no installable replacement KMD or Vulkan ICD. GPU firmware
> is a separate dependency. [See exactly what has been tested.](docs/VERIFIED.md)

## Run the VR layer

**You need:** Windows x64, PowerShell, Git, Visual Studio C++ x64 build tools, and
your installed graphics driver. Connect the headset through your existing
ALVR/SteamVR setup first.

```powershell
git clone https://github.com/oifrenchfry/arc-open-graphics.git
cd arc-open-graphics

# Fetch pinned headers + a project-local Windows SDK, then build.
.\arc.ps1 -Track vr -Action prepare
.\arc.ps1 -Track vr -Action build
.\arc.ps1 -Track vr -Action test

# Launch the actual OpenXR application with the layer enabled.
.\arc.ps1 -Track vr -Action run -Application "C:\Games\YourOpenXRApp.exe"
```

Layer activation is limited to the launched process and its descendants. Your
system-wide OpenXR runtime and graphics driver stay in place. Logs live in
`out/logs/`.

For binary builds, extract the complete release archive and run its `arc.ps1`.
[Get a Windows build from Actions](https://github.com/oifrenchfry/arc-open-graphics/actions/workflows/build.yml)
or [read the full launch guide](vr/README.md).

<details>
<summary><strong>Experimental Vulkan synchronization workaround</strong></summary>

```powershell
.\arc.ps1 -Track vr -Action run -Application "C:\Games\YourOpenXRApp.exe" -SerializeVulkan
```

Waits for the application's Vulkan queue before releasing an OpenXR swapchain
image. This can help investigate synchronization behavior, but can substantially
reduce performance. It does not repair missing extensions, incorrect image
formats, or driver internals. Default mode only traces and forwards calls.

</details>

## Work on the full open driver

The target is an independent **WDDM kernel driver + open userspace drivers**,
starting with Mesa ANV for Vulkan. Intel's proprietary Windows kernel driver is
not part of the final architecture.

```powershell
.\arc.ps1 -Track driver -Action status
.\arc.ps1 -Track driver -Action prepare
.\arc.ps1 -Track driver -Action build
.\arc.ps1 -Track driver -Action test
```

`prepare` fetches pinned Mesa source plus the project-local SDK/WDK. `build` produces
an unsigned, compile-only kernel image; `test` checks the shared C driver core.
The miniport deliberately refuses registration, and `run` remains unavailable.
The project's status is
[machine-readable](driver/status.json), and the
[driver roadmap](driver/README.md) spells out the implementation boundary.

### The road ahead

- [x] Native Windows build, opt-in launcher and OpenXR API-layer foundation.
- [x] Automated loader-chain, dispatch, lifetime and process-launch tests.
- [x] Hardware-verified bidirectional D3D11/Vulkan stereo-image sharing.
- [x] Compile-only native WDDM kernel foundation, PCI/BAR validation and versioned query ABI.
- [ ] Verify the VR layer and optional workaround on live headsets.
- [ ] Implement the independent A770 WDDM kernel driver.
- [ ] Bring up GPU memory, command submission, synchronization and recovery.
- [ ] Connect ANV, implement presentation, and validate Vulkan/OpenXR workloads.
- [ ] Expand graphics/video API coverage with explicit support status.

## Build, test, contribute

With an installed Windows SDK:

```powershell
.\scripts\fetch-sources.ps1 -Track vr
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

GitHub Actions runs the checks without a headset. The hardware transport harness
is separate and requires an actual Intel GPU:

```powershell
.\scripts\build.ps1 -Track driver-tools -Test
```

```text
vr/          OpenXR API layer + manifest
driver/      Independent-driver roadmap + capability status
src/         WDDM and graphics-sharing development tools
tests/       Mock-runtime and process-launch contract tests
scripts/     Pinned dependencies, builds and packaging
```

Start with [CONTRIBUTING.md](CONTRIBUTING.md). Pick
[a VR issue](https://github.com/oifrenchfry/arc-open-graphics/issues/new?template=vr.yml)
or [a driver milestone](https://github.com/oifrenchfry/arc-open-graphics/issues/new?template=driver.yml).
Fix shared graphics operations; use games as regression cases.

## Support development

[Crypto donation information →](DONATE.md) Monero and XRP are planned, with Bitcoin
as an optional additional choice. Wallet setup is pending; no receiving addresses
or live payment links are published yet. Donations are voluntary and separate from
the project's MIT license.

## License and notices

Original project code and artwork are [MIT licensed](LICENSE), copyright 2026
oifrenchfry and Arc Open Graphics contributors. [NOTICE.md](NOTICE.md) explains the
scope, upstream dependencies, attribution and experimental status. Upstream
licenses and proprietary SDK/firmware terms remain separate.

---

<p align="center">
  <sub>Independent community project. Not affiliated with or endorsed by Intel, Valve, or Meta.</sub><br />
  <sub>Original project code: MIT. Upstream code, SDKs, firmware and driver binaries retain their own licenses.</sub>
</p>
