# Full open driver track

Goal: replace the Windows host graphics stack for Arc A770 with open source code,
including an independent WDDM kernel driver and open userspace graphics drivers.
Intel's proprietary Windows kernel driver is not part of the final design.

**Status: compile-verified kernel foundation.** The build now produces an unsigned
native x64 `.sys` containing the independent WDDM shell and shared driver core.
DriverEntry deliberately refuses registration while the callback contract is
incomplete. Hardware initialization, GPU execution and the ANV UMD are not available.
There is no installation package. Firmware remains a separate dependency.

```powershell
./arc.ps1 -Track driver -Action status
./arc.ps1 -Track driver -Action prepare
./arc.ps1 -Track driver -Action build
./arc.ps1 -Track driver -Action test
```

`prepare` retrieves pinned Mesa source plus matching official SDK/WDK packages into
the workspace. `build` compiles the kernel milestone and its host tests. `test`
also executes the shared-core checks. The artifact is `out/driver/arc_kmd.sys`;
no command loads, signs or installs it, and `run` explicitly reports unavailable.

Implemented software includes A770 PCI identity checking, 32/40/48/64-bit resource
length decoding, translated BAR0/BAR2 resource planning, and a pointer-free,
versioned capability-query ABI. The kernel shell has typed WDDM callbacks for
context lifetime, read-only PCI/resource discovery and that query. See the
[kernel milestone](kmd/README.md) and [ABI contract](abi/README.md).

Development tools that use the installed driver remain available separately:

```powershell
./scripts/bootstrap-sdk.ps1
./scripts/build.ps1 -Track driver-tools -Test
```

## Intended stack

```text
Vulkan / Direct3D / OpenGL / video / OpenXR applications
                    |
          open userspace implementations
         (ANV port first; other APIs later)
                    |
       versioned project-owned userspace/KMD ABI
                    |
        independent open WDDM kernel driver
                    |
        Intel Arc A770 hardware + firmware
```

The VR layer is an optional userspace component above either compatible graphics
stack. It is not a kernel driver and does not make the installed Intel stack open.

## Milestones

1. Complete the mandatory WDDM callback contract around the compile-verified
   miniport foundation. Extend the initial userspace/kernel query ABI and define
   an isolated lab test setup before attempting registration.
2. Implement device initialization, firmware loading, interrupts, power transitions,
   and reset/recovery. Demonstrate initialization without treating unsupported
   callbacks as successful.
3. Implement GPU memory allocation, residency, address translation, queues,
   synchronization, command validation, and timeout recovery. Verify a minimal
   GPU operation independently of Intel's Windows driver.
4. Connect ANV to the project-owned ABI; port discovery, compiler dependencies,
   allocation, submission, external images, and Win32 presentation. Build an actual
   Vulkan ICD DLL and pass relevant conformance tests before claiming support.
5. Validate OpenXR stereo images, synchronization, pacing and ALVR streaming across
   applications; implement other graphics/video APIs with explicit capability status.

The earlier experiment of connecting ANV to Intel's existing KMD is documented in
[PORTING.md](../docs/PORTING.md). It is optional research, not the full-driver goal.

## Source and release boundaries

Track kernel work, userspace work, and firmware dependencies independently in
`status.json`. Preserve licenses when reusing Linux/Mesa code. Kernel-derived work
may have different licensing requirements from this repository's original MIT
userspace utilities. Do not add undocumented binary payloads or extracted firmware
to the repository as though they were original open source code.

An eventual driver release requires an actual KMD, matching userspace components,
device-specific INF, signing strategy, and tested recovery procedure. Those are
future artifacts, not functionality of the current VR release.
