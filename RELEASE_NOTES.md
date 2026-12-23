# v0.1.2

Fix health reads of factory-fresh cartridges whose CM has no cartridge status page (page `0x105`).

- Recognize media whose page table contains only manufacturer pages: report data cartridges as uninitialized and cleaning cartridges as unused.
- Stop requesting page `0x105` when the page table proves it does not exist, so a blank cleaning cartridge no longer fails with "Invalid page directory".
- Estimate cleaning-cartridge use from the manufacturer tape length when no status page is present.
- Verify the page tables are fully read before treating a missing page as absent.
- Reject a listed but unreadable status page instead of reporting the media as factory-fresh.
- Require a readable zero-load status page when one is present before classifying media as unused.
- Read the full declared CM capacity: 8 KiB, 16 KiB and 32 KiB chips have 256, 512 and 1024 blocks, not one fewer.
- Use `READ BLOCK EXT` for block 255 and above, since `READ BLOCK` only addresses blocks 0-254.
- Tolerate a chip that does not expose its final block during a full dump: the block is left zero-filled and the dump completes.
- Add a synthetic factory-fresh cleaning-cartridge fixture plus C parser and dump-tool regression coverage.

## Validation

- C parser and JavaScript dump-tool regression suites passed.
- Both supplied physical blank-cartridge dumps (an unused LTO-5 data cartridge and an unused universal cleaning cartridge) parse successfully with the host parser and the offline tool.
- Hardware-tested on Momentum mntm-012 (`d3f89dfe`), API 87.1, against a factory-fresh LTO-5 data cartridge and a factory-fresh universal cleaning cartridge. Both now report a result instead of failing with "Invalid page directory".

## Download

`lto_cm_probe-0.1.2-mntm-012.fap` is built for Momentum mntm-012 (`d3f89dfe`), API 87.1. Copy it to `/apps/NFC/` on the Flipper Zero SD card. A SHA-256 checksum is supplied in `SHA256SUMS`.

# v0.1.1

Fix health reads of uninitialized LTO data cartridges whose factory page table contains no initialisation or usage-history pages.

- Recognize a complete factory-style directory with one valid status page and zero loads.
- Display an uninitialized-cartridge result with manufacture date, zero loads, and usage marked N/A.
- Preserve errors for incomplete reads and inconsistent layouts.
- Add matching offline JSON/Markdown reporting and a synthetic regression fixture.

## Validation

- C parser and JavaScript regression suites passed.
- The C parser was also checked against the supplied physical blank-cartridge dump. The original dump is not included in the repository.
- The fix passed a user hardware test on Momentum mntm-012 (`d3f89dfe`), API 87.1.

## Download

`lto_cm_probe-0.1.1-mntm-012.fap` is built for Momentum mntm-012 (`d3f89dfe`), API 87.1. Copy it to `/apps/NFC/` on the Flipper Zero SD card. A SHA-256 checksum is supplied in `SHA256SUMS`.

Factory layouts from other vendors and LTO generations have not been verified on hardware.
