# Full open driver track

Goal: replace the Windows host graphics stack for Arc A770 with open source code,
including an independent WDDM kernel driver and open userspace graphics drivers.
Intel's proprietary Windows kernel driver is not part of the final design.

**Status: design/research. There is no runnable replacement driver or installable
driver package.** The project does not ship an empty `.sys` or fake Vulkan ICD.
Firmware is a separate dependency; a blob-free firmware replacement is not claimed.

```powershell
./arc.ps1 -Track driver -Action status
./arc.ps1 -Track driver -Action prepare
```

`prepare` retrieves pinned Mesa source. It does not install a driver. `build`,
`test`, and `run` fail explicitly until independent driver components exist.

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

1. Design a WDDM miniport, resource lifetime model, and userspace/kernel ABI using
   Intel manuals and Linux i915/xe implementations as references. Select the WDK
   version and define a separate-machine kernel testing setup.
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
