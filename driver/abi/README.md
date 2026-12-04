# Arc userspace/kernel ABI v1.0

The initial ABI is a fixed-width, pointer-free 48-byte capability query. It is
implemented by the shared C core and wired to the compile-only WDDM escape callback.
The miniport is not registered, so no live kernel channel is currently available.

| Offset | Bytes | Field | Query input |
| --- | --- | --- | --- |
| 0 | 4 | `header.size` | 48 |
| 4 | 2 | `header.major` | 1 |
| 6 | 2 | `header.minor` | 0 |
| 8 | 4 | `header.opcode` | 1: query capabilities |
| 12 | 4 | `header.flags` | 0 |
| 16 | 8 | `header.request_id` | Caller-selected correlation value |
| 24 | 8 | `software_capabilities` | 0 |
| 32 | 4 | `vendor_id` | 0 |
| 36 | 4 | `device_id` | 0 |
| 40 | 4 | `implementation_stage` | 0 |
| 44 | 4 | `reserved` | 0 |

The response preserves the validated header and request ID. It reports software
PCI/resource validation capabilities, `8086:56a0`, and bring-up stage 1. The GPU
submission bit is clear. This describes implemented software, not initialized
hardware. Stage 2 is reserved for a complete WDDM callback contract and does not
by itself imply GPU execution support.

Unknown versions, operations, flags and nonzero reserved/output input fields are
rejected. Both input and output lengths must be exactly 48 bytes. Invalid requests
leave the response buffer unchanged. The implementation snapshots the input before
validation and supports in-place and unaligned wire buffers.

Future allocation/mapping/submission operations require separate designs covering
ownership, handle generations, process isolation, bounds and lifetime validation.
They must not be introduced by accepting arbitrary pointers or private binary blobs.
