# Independent WDDM kernel milestone

This is original project code compiled against the official Microsoft WDK. It does
not forward hardware operations to Intel's Windows driver or modify that binary.

## What exists

* A native AMD64 kernel image, linked with kernel libraries and stack-cookie support.
* Typed WDDM entry points, nonpaged adapter context allocation, cleanup and software
  stop bookkeeping.
* A read-only PCI identity/discovery path restricted to `8086:56a0` (A770). A750 and
  other Intel devices are deliberately outside this first target.
* A PCI bus-interface query and translation path matching BAR0/BAR2 to PnP-assigned
  system memory ranges; no assumption that bus and system addresses are identical.
* 32-bit and large-resource length decoding without truncating a 16-GiB aperture.
* A shared C resource planner rejecting missing, duplicate, overlapping, misaligned,
  overflowing and undersized resources before any mapping.
* An initial capability-query escape ABI. No arbitrary memory/register read/write,
  mapping, firmware, allocation or command-submit escape is exposed.

The core is compiled into both the kernel image and a host test executable. Host
tests verify the core's behavior with synthetic input; they do not execute WDDM
callbacks or access the A770.

## Registration and hardware boundary

DriverEntry obtains the current implementation stage from the shared core. During
`ARC_STAGE_BRINGUP`, it returns `STATUS_NOT_SUPPORTED` before `DxgkInitialize`.
The callback table is incomplete and must not be registered. Do not bypass this
gate to make a load test appear successful.

The discovery callback itself also returns `STATUS_NOT_SUPPORTED` after validating
resources. It does not map/write registers, initialize display/firmware/engines,
enable interrupts or advertise present sources. The interrupt handler claims no
interrupt, and GPU submission capability is never reported.

The BAR2 CPU aperture length is not the total usable GPU-memory budget: hardware
memory topology, reserved regions and compression metadata are future work.

## Build and verification

```powershell
./arc.ps1 -Track driver -Action prepare
./arc.ps1 -Track driver -Action test
```

`scripts/build-driver.ps1` uses matching SDK/WDK 10.0.28000.3231 packages, MSVC x64,
`/kernel`, `/GS`, and warnings-as-errors. It checks the resulting PE image's Native
subsystem, AMD64 target, ASLR/NX flags and kernel-only imports. These checks do not
establish that the driver boots, is signed, initializes hardware, or renders.

There is no hardware-match INF, signing/install script, certificate creation,
test-signing change, or automatic system-driver replacement in this milestone.
The CI artifact is explicitly named `arc-kmd-compile-only-unsigned`.

## Next acceptance boundary

Complete the mandatory miniport callbacks and their resource-lifetime contract,
then test registration and read-only PCI/MMIO discovery in a separate recoverable
kernel-debugging setup. Registration success alone is not GPU support. Hardware
initialization, firmware, GPU addresses, scheduling, interrupts, reset/recovery,
memory isolation and command validation must precede usable ANV submission.

## References

* [Microsoft: DriverEntry for a display miniport](https://learn.microsoft.com/en-us/windows-hardware/drivers/display/driverentry-of-display-miniport-driver)
* [Microsoft: StartDevice contract](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/dispmprt/nc-dispmprt-dxgkddi_start_device)
* [Microsoft: PCI configuration reads](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/dispmprt/nc-dispmprt-dxgkcb_read_device_space)
* [Microsoft: assigned resource descriptors](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/ns-wdm-_cm_partial_resource_descriptor)
* [Linux Xe BAR definitions](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/xe/regs/xe_bars.h)
* [Linux Xe MMIO initialization](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/xe/xe_mmio.c)
* [Linux Xe VRAM initialization](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/xe/xe_vram.c)

These references informed the design; no Linux kernel source is copied into this
milestone. Reused code in later changes must retain its original license notices.
