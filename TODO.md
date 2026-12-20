# esp32mac3 roadmap

Proposed work in priority order. See [Development](README.md#development) for the current project.

1. **Scope 68030 MMU fault delivery.** Done (2026-12-20, `esp32emu` Musashi):
   populated 68030 Format `$A` short bus cycle fault stack frame (`SSW` with
   `FC`/`DF`/`RW`/`FC2..0` and `Data Cycle Fault Address`) in
   `m68ki_stack_frame_1010()`/`m68ki_stack_frame_1011()`, switched
   `m68ki_exception_bus_error()` to Format `$A` on 68020+, added Format
   `$A`/`$B` `RTE` handling in `m68k_in.c`, and delivered bus errors on
   68030 MMU faults (`MMUSR_I`, `MMUSR_L`, `MMUSR_W` on write, `MMUSR_S` on
   user) in `m68kmmu.h` when `M68K_BUS_ERR_ENABLE` is on (without setting
   `M`/`U` or caching the faulting page). Verified in `musashi/test`
   (`test_mmu_faults`: unmapped read + write-protected write -> Format `$A`
   `0xA008`, `SSW`, `PC`, fault addr, descriptor repair + `PFLUSHA` + `RTE`
   instruction restart) and regression-checked on LC II, LC III, TT, and
   Falcon.

2. **Exercise the 12-inch display on the Tab5.** Host investigation done
   (2026-12-20): LC II on 12-inch (512×384) with `PRAM $58 = $84`
   (Thousands / 16-bit) boots cleanly to the 16-bit Finder desktop with
   Extensions Off (Shift) and on System 7.5.5; the hang on `MacOS761.dsk`
   with Extensions On is a Mac OS 7.6.1 extension (`Get1Resource('code', 1)`)
   scanning `SysZone` up to its own address (`A2`) for the `0c6f 0064 0006
   6646` Level-1 interrupt patch and looping (`beq $1ad702`) when its own
   handle lands below the target in 16-bit mode — not a video/hardware bug.
   Left: hands-on check on the Tab5.

3. **Translate the LC III's 68030 code into RISC-V.** The LC III gets 9.4 of
   its 25 MHz (37%, since 2026-11-28, with the fetch pointer; 8.1 MHz
   scrolling a window) with the interpreter at ~80% of core 1: Musashi's
   own work is still the cost.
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
     state as the interpreter. On the Tab5: the LC III's CPU MHz on the
     workloads of `docs/cpu-cost-2026-11-28.md` against 9.4 MHz idle and 8.1
     scrolling, and the LC II no slower.
   - **Size.** A project of several steps, each checked on its own; the
     shared component first.
