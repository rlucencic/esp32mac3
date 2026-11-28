# esp32mac3 roadmap

Proposed work in priority order. See [Development](README.md#development) for the current project.

1. **Separate LC III execution cost from presentation.** Run identical Finder
   and active drawing workloads on the LC II and LC III. Profile Musashi, the
   MMU and Sonora by frame on the Tab5. If fetch is a major cost, try one
   RAM/ROM fast path with checks for mapping changes, page boundaries and
   unchanged guest output.

2. **Scope 68030 MMU fault delivery.** Start with a host guest program that
   touches an unmapped or write-protected page. Check translation, fault
   status, stack frame and restart behavior against a 68030 reference. Boot
   both models as regression checks before trying virtual memory.

3. **Exercise the 12-inch display on the Tab5.** Boot the LC II and LC III into
   512×384 with Thousands enabled, change depth and restart from the saved
   selection. Compare colour ramps with the host and check the LC II’s expected
   depth limit at 640×480.

4. **Translate the LC III's 68030 code into RISC-V.** The LC III gets 6.9 of
   its 25 MHz (27%) with the interpreter at ~85% of core 1. Start once item 1
   shows that Musashi's own work is the cost, and the fetch fast path isn't
   enough.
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
