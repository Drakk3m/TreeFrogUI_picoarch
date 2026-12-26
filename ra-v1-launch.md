# RA-POC-01.3 Milestone A

The launcher resolves an external package under the immutable contract e0c5a49f391759974315fcde426c9ad666fadd5a in FrogUI. It admits the compiled FCEUmm digest only. It loads the approved core from a sealed Linux memfd and checks SHA-256 over the sealed effective ROM before passing its descriptor path into Libretro. The identity locator remains the original ROM argument. Package data is read through no-follow directory descriptors. A single exact raw NES identity, selected local profile and one original-local definition set are needed. The highest recognized matching revision is checked without rollback. The evaluator checks the actual RAM pointer and size after load and uses the existing forward-frame path. The original laboratory reader is the fallback path when no generalized session is selected.

The QEMU test adapter uses the same library loader, content loader and forward-frame function as PicoArch. It replaces display, audio and controller callbacks. Run tests/build_ra_v1_launch_host.sh with the absolute SF3000 SDK directory, a new absolute working directory and the pinned rcheevos source directory. Then pass QEMU 8.2 or newer, the SDK sysroot, that working directory, the physically approved MIPS FCEUmm library and the pinned contract fixtures directory to tests/run_ra_v1_launch_host.py. The SDK's bundled QEMU 3.0 returns ENOSYS for MIPS memfd_create. The Ubuntu QEMU 8.2 executable supports it and runs the approved binary without altering the digest allowlist. The test runner stages only controlled local fixtures.

A full device link includes ra_lab.c, ra_v1_launch.c, ra_v1_snapshot.c, ra_v1_nes.c, the pinned rcheevos runtime sources and static libcrypto. The build must include FrogUI/common from the reconciled platform mapping checkout. Confirm MIPS32r2 little-endian o32 hard-float and check the dynamic dependencies using readelf.

The reader currently covers exact plain raw NES associations and printable ASCII package strings. It fails closed for non-ASCII or Unicode-escaped strings until target NFC normalization is available. Optional archive or alternate content identity fields are outside this adapter. Documents are limited to 192 KiB, depth 10 and 2,048 tokens in ra_v1_launch.c and ra_v1_limits.h. Traversal considers at most 4,096 directory entries per scan. The provider file on the SD cannot authorize a core or memory region. Optional artwork and metadata do not participate in activation. An unavailable sealed handoff keeps ordinary launch available. Physical support for memfd sealing and the target runtime's dynamic linker remain to be verified.

Milestone A observes session unlocks only. It does not open or update v1 progress slots. Gallery and Home remain on their prior readers.

## RA-K09 native NES evaluator

The launch path preserves the exact condition bytes. The pinned rcheevos parser consumes the complete condition. PicoArch checks the v1 wire limits and a 128 KiB aggregate of native standalone trigger sizes, including their memory-reference allocations. The runtime shares references, and also allocates trigger tables and bookkeeping, so the sum is a workload guard rather than an exact heap measurement. There is no separate per-trigger allocation, term-count or hit-target cap. ASCII space is permitted so the native 16-bit operand spelling is retained. Other whitespace and control bytes remain invalid.

The approved FCEUmm provider exposes exactly the live 2 KiB of NES system RAM. Every rcheevos read checks the effective address and width before assembling the little-endian value. The provider does not infer a RAM mirror, mapper RAM, or another region. rcheevos handles operand widths and transforms.

Unlock callbacks are staged in a fixed-size frame buffer. A failed read discards all staged events and destroys that launch's evaluator, including the shared memory references, previous values and hit counters. The game keeps running. Relaunch starts a fresh evaluator with the recovered durable scope. No new-progress writes, badges or popups are emitted from an invalid evaluation. Previously durable unlocks and already queued writes from earlier valid frames are retained.

This is fail-closed for an indirect address temporarily outside the qualified view. A later implementation can consider recoverable per-evaluation state isolation only after the pinned runtime's shared state and target costs are measured. Authoring diagnostics from rc_validate_trigger_for_console are for inspection. Like the upstream client, the runtime uses native parser success and validated memory access as separate gates. A condition that the parser cannot execute is a fatal parse error. A provider or live memory mismatch is an execution error. Neither becomes a partial set. The old six-achievement laboratory path stays separate as an accepted regression fixture.

## RA-FULL provider candidate

The existing RA-K09 iteration now includes the generic provider path on the paired Enhanced #19 and PicoArch #6 branches. Launch selects by exact installed core digest, effective content, canonical platform and runtime memory exposure. FCEUmm retains its accepted NES loader. Gambatte and VBA Next use the core's buffer-loading path, with a private read-only copy of the effective bytes retained until content unload. Their definitions, badges, profile, event identities, alternating slots and worker use the same v1 implementation as NES. The local core trust policy retains its documented pathname replacement risk on stock firmware.

| Target | Provider evidence | Regions in this candidate |
|---|---|---|
| NES / FCEUmm | Accepted physical baseline, 22 QEMU regressions | Verified 2 KiB RAM |
| GB / Gambatte | Pinned binary and controller probe | Fixed WRAM, HRAM, exposed I/O, cartridge RAM; extra MBC5 banks via live raw SRAM |
| GBC / Gambatte | Pinned binary and controller probe | GB regions plus qualified extra WRAM banks |
| GBA / VBA Next | Pinned binary and controller probe | RA IWRAM/EWRAM and qualified save region, checked cross-region widths |
| Gearboy | K10 evidence; no runtime activation | Independently qualify descriptor and cartridge bank semantics |
| mGBA/GBA | Reproduced SIGBUS in QEMU restore and oversized save descriptor relative to backing | No activation |
| gpSP/GBA | Full pathname required, save backing missing from qualified map and no RA advertisement | No activation |

An exact known core must advertise achievement support and supply the expected live map. ROM/VRAM/echo and unqualified banking are not exposed by the new providers. A missing region or invalid width ends the evaluation session before any staged event can be published. Ordinary gameplay and previously durable progress remain available. Reset and restore rebind the live view and restart trigger evaluation after the existing warmup.

Under the new ROM buffer path the physical cartridge limits are 8 MiB for GB/GBC and 32 MiB for GBA. The transport remains v1 with 192 KiB document, 128 rows, 1,024 bytes per condition, 128 KiB native-size aggregate, 384 KiB preparation, existing 64x64 badge limits and two progress slots. Native trigger sizes and the separate package/asset costs must be measured before scaling those limits with Studio. No schema or profile selection changes are required for diagnostic round trips. Studio's fresh commercial exporter and authorization remain separately gated.

For physical A/B measurement place a text file named `RA-diagnostics-reports/measure-ra` containing `on` or `off` on the test SD, run the same game and input sequence, and exit normally. PicoArch writes `last-ra-perf-on.txt` or `last-ra-perf-off.txt`. Reports include launch time, forward-frame timing, evaluator thread CPU, process peak RSS, and SF3000 audio ring starvation recoveries. A starvation recovery is a frontend buffering measure, not a DAC telemetry counter. Remove the marker after testing. OFF leaves the evaluator inactive, so it cannot mint progress during the baseline. Use a test player in Studio for repeated clean runs. QEMU does not exercise the physical audio driver.

Run `tests/run_ra_v1_mapped.py QEMU SYSROOT WORK K10_CORES K10_PROBES REFERENCE_SD_ZIP` after building the host-launch adapter with the SDK. It creates original controller-gated fixtures from the K10 probes and simulates the stock kernel's unavailable seal only in the harness. It tests no-input, real A-button unlock, reset/restore, notification, restart, duplicates and measurement OFF on each provider. Tests do not write emulated memory from the harness.

Hardware Diagnostics was recovered independently as H0.1 Guiado Plus StartupFix, with its original source and Ports script. Its physical framebuffer visibility remains pending per the recovered build report. It is an optional separate package and does not replace RA Diagnostics or enter the RA-FULL runtime overlay.
