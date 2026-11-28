/*
 * The 68030's opcode fetch through a pointer (TODO 1, docs/cpu-cost-2026-11-28.md):
 * Musashi's m68k_read_instr_16 hook, given to its sources by the project's
 * CMakeLists.txt and the host Makefile (-include). The page the code runs
 * in is read through a host pointer while nothing that decides where its
 * words come from has changed: translation on or off as it was, the
 * supervisor bit (the function code) as it was, and with translation on
 * the MMU's cached translation of the page (its m68ki_mmu_last entry, which
 * the MMU empties whenever translation changes) still the same logical and
 * physical page. Anything else goes through mem.c's mac_read_instr_16():
 * the translation and the read as before, which also fills the pointer for
 * a page of plain RAM or ROM.
 */
#ifndef MAC_FETCH_H
#define MAC_FETCH_H

#include <stdint.h>

/* (m68kcpu.h's m68ki_mmu_last_t) */
typedef struct {
    unsigned int tag, phys;
} mac_fetch_entry_t;

typedef struct {
    unsigned int page, mask;            /* the logical page (1: none) */
    uintptr_t host;                     /* host + a: the word at logical address a in it */
    const mac_fetch_entry_t *ent;       /* the MMU's translation of it (translation off: one of ours) */
    unsigned int tag, phys;             /* the entry as it was */
    int mmu;                            /* translation on */
    unsigned int s;                     /* the supervisor bit */
} mac_fetch_t;

extern mac_fetch_t mac_fetch;
unsigned int mac_read_instr_16(unsigned int a);

/* (expanded inside m68kcpu.h's opcode fetch: PMMU_ENABLED and FLAG_S are
 * defined there) */
#define m68k_read_instr_16(A) __extension__ ({                                          \
    unsigned int a_ = (A);                                                              \
    ((a_ & mac_fetch.mask) == mac_fetch.page && PMMU_ENABLED == mac_fetch.mmu &&       \
     FLAG_S == mac_fetch.s && mac_fetch.ent->tag == mac_fetch.tag &&                    \
     mac_fetch.ent->phys == mac_fetch.phys)                                             \
        ? (unsigned int)*(const uint16_t *)(mac_fetch.host + a_)                        \
        : mac_read_instr_16(a_);                                                        \
})

#endif
