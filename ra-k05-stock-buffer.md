# RA-K05 stock-firmware verified-buffer investigation

The R36SX physical test confirmed ENOSYS for sealed files and read-only protection of an anonymous private mapping on Linux 4.4.186-release. The two results are independent. The sealed path stays available when its checks pass.

## ROM provider

The loader reads a bounded effective raw NES file once into a private anonymous mapping, rejects incomplete or growing reads, protects the mapping read-only, and computes SHA-256 over the same byte range delivered to Libretro. The loader uses the digest to validate the existing external v1 package before handing off data. The exact approved FCEUmm advertises the NES buffer override and nonpersistent lifetime. Buffer use is confined to raw NES launches under this existing verified provider. The mapping lives through retro_load_game, then is freed. Other launches retain the existing full-path and legacy behavior. There is no frame-time filesystem access or hashing.

Accidental changes to ROM bytes are detected by the expected digest. Replacing the directory entry after copy, or changing the file after the private mapping is filled, cannot change the mapped bytes. If a writer modifies the source during copying, only an exact match of the resulting span to the expected digest qualifies. mprotect catches ordinary accidental writes through the mapping. It does not prevent code in the same process from changing protection or a privileged actor from altering the process. Executing only the approved core remains a separate precondition.

## Core gate and proposed review

The approved hash must authorize the exact bytes actually loaded as executable. The current verified sealed-core route provides that link. The stock kernel cannot establish it. Hashing the SD path before dlopen, hashing after dlopen, or pinning an ordinary read-only descriptor does not establish immutability from verification through loading and subsequent demand paging. A different directory entry is a replacement concern. The same inode can also change in place. Do not resolve either problem by treating filesystem permissions as a seal.

A protected local offline trust anchor remains a design decision. Options for future review include a trusted pre-integrated core with reproducible build identity and equivalent provider qualification, or an independently established kernel-verified immutable store. Neither was available for this stock image and exact installed binary. The existing Contract v1 raw SHA-256 identity already supports the verified ROM span. No change to v1 is needed for this ROM provider. Any future proposal to accept a weaker or different executable trust class must explicitly define the trust anchor, attacker assumptions and launch-to-evaluation lifetime, and be reviewed before enabling that class.

Without verified code identity, use ordinary Libretro gameplay with generalized achievements disabled. No paths, aliases, profiles, SQLite ownership, legacy laboratory behavior or progress format change. No new generalized evaluator is enabled on stock firmware.

## Verification

The MIPS/QEMU replay with the existing trusted sealed core exercised the actual new buffer path through six Treasure Trail unlocks, durable progress and restart without duplicate events. The launch matrix covers wrong content, wrong core and the original legacy fixture. On the old QEMU syscall-unavailable control, ordinary gameplay completed and generalized activation remained off. The control is independent of physical hardware.

The separate Ports evidence collector repeats the original seal test and records the installed core file hash and the optional Treasure Trail protected buffer hash. It never loads the core or enables achievements. That package can run on a test SD without an interactive shell. It is not an installable stock-runtime acceptance candidate.
