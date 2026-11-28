# esp32mac3 roadmap

Proposed work in priority order. See [Development](README.md#development) for the current project.

1. **Tell the presenter which lines changed.** Measured (2026-11-28,
   `docs/cpu-cost-2026-11-28.md`): Musashi's register copy for bus errors
   (15% of core 1) is gone (`CONFIG_M68K_NO_BUS_ERRORS`) and the opcodes
   come through a pointer (`mac_fetch.h`): the LC III 7.1 → 9.4 MHz idle,
   the LC II at full speed (99% scrolling a window). What's left here: the
   presenter renders every line of a changed frame to find the changed
   ones, and the CPU runs 12-14% slower while it does (the LC III 9.4 →
   7.65 MHz scrolling). A bit a line set where the CPU writes VRAM
   (Sonora's and the V8's) would tell it which; check the host's pictures
   the same, the Tab5's cycles a second while scrolling up.

2. **Scope 68030 MMU fault delivery.** Start with a host guest program that
   touches an unmapped or write-protected page. Check translation, fault
   status, stack frame and restart behavior against a 68030 reference. Boot
   both models as regression checks before trying virtual memory.

3. **Exercise the 12-inch display on the Tab5.** Boot the LC II and LC III into
   512×384 with Thousands enabled, change depth and restart from the saved
   selection. Compare colour ramps with the host and check the LC II’s expected
   depth limit at 640×480.

4. **Translate the LC III's 68030 code into RISC-V.** The LC III gets 9.4 of
   its 25 MHz (37%, since 2026-11-28, with item 1's fetch pointer) with the
   interpreter at ~80% of core 1: Musashi's own work is still the cost.
   - **What to reuse.** esp32ami's translating core for the A1200's 68EC020
     (`../esp32ami/docs/jit-design-2026-11-27.md`). Hot code reached by a
     jump becomes blocks of up to 16 instructions, run as RISC-V. Exits
     link to the next block, computed exits (RTS, JMP (An)) keep their
     last targets, and a slice that ended inside a block resumes there.
     Writes into code drop the blocks they hit, through a mask per 256-byte
     page. Instructions without a translation call their Musashi handler.
   - **Step 1: share it.** Move the machine-independent parts into
     `../esp32emu`: the encoder (`rv.h`), the host's RISC-V interpreter
     (`rvsim.c`), the block cache, links, resumes and write masks, and
     `jit_test`'s method (each case run by the interpreter and by the
     translated code, the registers, flags, cycles and memory compared).
     Build all of esp32emu's projects; esp32ami's checks must come out
     the same.
   - **Step 2: the LC III's own side.** Data accesses go through
     `mmu_last`'s page cache to `mem.c`'s RAM, ROM and VRAM windows, and
     through the callbacks for the rest. Blocks are keyed by logical PC and
     their write masks by the physical pages they were fetched from.
     Changing the MMU's state (TC, CRP, SRP, PFLUSH) drops every block.
     First count, on the host, how often Mac OS 7.6.1 does that in a Finder
     session. A block ends at a PMOVE or PFLUSH, keeping the "fetched before
     the PMOVE" lesson. FPU, MOVEC and MMU instructions call their handlers.
   - **Cycles.** Musashi's table scaled by `cpu_scale`, as now. There's no
     cache timing to copy, unlike the A1200.
   - **Checks.** On the host: the extended `jit_test` for the 68030, then
     boots and Finder sessions on both models, giving the same pictures and
     state as the interpreter. On the Tab5: the LC III's CPU MHz on item 1's
     workloads against 6.9 MHz, and the LC II no slower.
   - **Size.** A project of several steps, each checked on its own; the
     shared component first.
