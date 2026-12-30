# RA-POC-01.3 Milestone B

PicoArch uses the launch adapter and immutable Achievement Data Contract v1 at e0c5a49f391759974315fcde426c9ad666fadd5a. The validated profile, exact content identity and selected definition digest and revision establish the canonical scope. Session open reads the two named slots through a directory descriptor with one exclusive writer lease. It checks envelope and scope hashes, event IDs and record semantics before using either slot. Valid slots are merged by achievement ID. Reconciliation prefers the earliest trusted timestamp and then the canonical lexical event order. A corrupt pair stays unknown and its files are preserved. A new scope starts at generation zero.

The worker holds at most one queued event per admitted achievement and keeps I/O outside the frame loop. It replaces the older or invalid slot through the existing exclusive, file-synced, atomic rename and directory-sync protocol. Unresolved failures are logged. A post-rename directory-sync failure marks the scope uncertain for the rest of the session. Normal unload joins the worker and drains queued work before releasing the scope lease. The device has no automatic repair or migration for older laboratory progress.

The RGB565 popup uses the resolved title and predecoded, digest-checked badge when available. The accepted generic icon and title-ID fallback remain available. The colored border and symbol show pending, durable, unsaved and uncertain states. The six-notification display queue and PCM chime are reused. Display queue saturation does not limit the 128-event persistence queue. Reset and successful state restoration clear transient evaluator state. Rewind restores transient state and renders without evaluating. All forward frames pass through the shared forward-frame routine. The headless harness exercises reset, state restoration, rewind rendering and forward bursts. It does not drive the physical Quick Resume, rewind or fast-forward controls.

The reader still restricts package strings to printable ASCII in ra_v1_launch.c parse() and ASCII locators in safe_locator(). Names, profile usernames, provenance and licenses, metadata titles/descriptions and ROM locators with valid NFC Unicode may fall back or be rejected. Full NFC acceptance remains required before final v1 conformance. Physical FAT directory sync, directory locking, seal support and physical timing remain unverified.

Resource policy is in ra_v1_limits.h and ra_v1_nes.h. The document budget is 192 KiB, nesting depth is ten and the preparation budget is 384 KiB. The loader keeps a bounded 2,048-token arena per open document and prepares JSON and badge assets before gameplay. Badge inputs are limited to 128 KiB and 64×64 pixels. Cached 20×20 previews require 800 bytes each. The worker uses a 128 KiB stack reservation, a bounded 128-event status array and one bounded serialization buffer. Resource figures in QEMU logs are host evidence, not a target performance claim.

## Read-only seal diagnostic

ra-seal-diag uses only anonymous memory and procfs. With operator approval, copy the standalone executable into a location on the test installation from which programs can already be executed, then use an existing supported shell and run:

```sh
cd /path/to/test-diagnostics
chmod +x ra-seal-diag
./ra-seal-diag
```

The program prints kernel release, machine, exact errno values and elapsed time for 24,592-byte and 1 MiB samples. A compatible run reports F_GET_SEALS result=15, successful procfs reopen, EPERM for writes, shrink and growth, and PASS for both samples. Kernel or policy incompatibilities are reported without altering any file and the program exits nonzero. Process RSS is a high-water estimate and may exclude memfd-backed kernel pages. Keep the primary card out of this test.
