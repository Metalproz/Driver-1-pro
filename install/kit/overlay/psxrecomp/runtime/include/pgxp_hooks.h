#ifndef PGXP_HOOKS_H
#define PGXP_HOOKS_H

/* PGXP dataflow-shadowing hook surface (ENHANCEMENTS.md G1.2/G1.3).
 *
 * The runtime keeps a host-only "shadow" of sub-pixel GTE projection results
 * and follows them BY PROVENANCE as the game moves them through registers and
 * RAM into a GP0 packet (pgxp.cpp). Generated code participates by calling
 * these hooks after the guest operation completes.
 *
 * Gating model (the G1.3 decision): the emitter writes PGXP_*() macro
 * invocations unconditionally; this header expands them to real calls only
 * when the translation unit is compiled with -DPSX_PGXP=1 (the pgxp build
 * variant). In the base variant the macros expand to ((void)0), so base
 * objects compile to exactly the pre-feature code — the feature costs nothing
 * unless a title links the pgxp target.
 *
 * RULES for emit sites:
 *   - Macro arguments MUST be side-effect free (they vanish in base builds).
 *   - Hooks run AFTER the guest architectural effect (value = what actually
 *     loaded/stored/resulted), so the shadow can validate against reality.
 *   - `cpu` must be in scope at every emit site (it always is in generated C).
 *
 * The interpreters (dirty_ram_interp.c, psx_interpreter.c) call the
 * psx_pgxp_* functions directly — they are runtime code compiled once, and
 * every hook early-outs on a single global when the feature is off.
 *
 * Overlay DLLs cannot link runtime symbols directly; they forward through the
 * PGXPHooks table below (OverlayCallbacks.pgxp, overlay_api.h). A NULL table
 * no-ops every hook — precision shadowing is a visual enhancement, never
 * load-bearing.
 *
 * LICENSING: this is a clean-room implementation of the publicly documented
 * PGXP technique (psx-spx, public design write-ups). Do NOT port code from
 * the vendored duckstation/ (CC BY-NC-ND) or beetle-psx/ (GPL) trees; they
 * are black-box behavioral oracles only. See ENHANCEMENTS.md G1.
 */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct CPUState;

/* Funnel entry points (implemented in runtime/src/pgxp.cpp). The raw
 * instruction word carries the op/rs/rt/rd/imm decode so the emitted call is
 * uniform per class; `value` is the architectural result of the operation.
 *
 *   load:   rt <- [addr]; value = loaded word/half/byte (post-extension)
 *   store:  [addr] <- rt; value = the stored word/half/byte
 *   alu:    rd/rt <- op(s1, s2); result = the written value (also LUI, HILO
 *           moves and MOVE idioms — the body decodes the class from instr)
 *   muldiv: HI/LO <- op(s1, s2)
 *   cop2:   MFC2/CFC2/MTC2/CTC2 (addr = 0) and LWC2/SWC2 (addr = guest addr);
 *           value = the transferred word
 */
void psx_pgxp_load  (struct CPUState *cpu, uint32_t instr, uint32_t addr, uint32_t value);
void psx_pgxp_store (struct CPUState *cpu, uint32_t instr, uint32_t addr, uint32_t value);
void psx_pgxp_alu   (struct CPUState *cpu, uint32_t instr, uint32_t result, uint32_t s1, uint32_t s2);
void psx_pgxp_muldiv(struct CPUState *cpu, uint32_t instr, uint32_t hi, uint32_t lo, uint32_t s1, uint32_t s2);
void psx_pgxp_cop2  (struct CPUState *cpu, uint32_t instr, uint32_t value, uint32_t addr);

/* Forwarder table for overlay DLLs (OverlayCallbacks.pgxp). Appended-last
 * member semantics apply: a NULL pointer (older host) means "no shadowing". */
typedef struct PGXPHooks {
    void (*load)  (struct CPUState *cpu, uint32_t instr, uint32_t addr, uint32_t value);
    void (*store) (struct CPUState *cpu, uint32_t instr, uint32_t addr, uint32_t value);
    void (*alu)   (struct CPUState *cpu, uint32_t instr, uint32_t result, uint32_t s1, uint32_t s2);
    void (*muldiv)(struct CPUState *cpu, uint32_t instr, uint32_t hi, uint32_t lo, uint32_t s1, uint32_t s2);
    void (*cop2)  (struct CPUState *cpu, uint32_t instr, uint32_t value, uint32_t addr);
} PGXPHooks;

#if defined(PSX_PGXP) && PSX_PGXP
#define PGXP_LOAD(instr, addr, val)              psx_pgxp_load(cpu, (instr), (addr), (val))
#define PGXP_STORE(instr, addr, val)             psx_pgxp_store(cpu, (instr), (addr), (val))
#define PGXP_ALU(instr, res, s1, s2)             psx_pgxp_alu(cpu, (instr), (res), (s1), (s2))
#define PGXP_MULDIV(instr, hi, lo, s1, s2)       psx_pgxp_muldiv(cpu, (instr), (hi), (lo), (s1), (s2))
#define PGXP_COP2(instr, val, addr)              psx_pgxp_cop2(cpu, (instr), (val), (addr))
#elif defined(PSX_C781_HOOKS) && PSX_C781_HOOKS
/* driver_personal C781 (#298): the base exe carries the hooks behind ONE runtime word (g_pgxp_cpu_hooks, set only when
 * PSX_C781=1 and PGXP is on): off = one global load + branch per guest load / store / ALU op, on = the pgxp variant's
 * dataflow (CPU-copied / CPU-built vertices keep their sub-pixel position + depth -> Steady 3D + perspective reach the
 * ground). Host-only (no guest-visible effect: hooks only write shadows). */
extern int g_pgxp_cpu_hooks;
#if defined(PSX_C809_PGXP_INLINE) && PSX_C809_PGXP_INLINE
/* driver_personal C809 (#328, 06.12.): inline fast paths for the hooks whose effect the generated call site can decide from
 * its CONSTANT instruction word (the emitter passes a literal: the class tests fold away at compile time). Active only with
 * g_pgxp_cpu_hooks == 2 (PSX_C809_PGXP=1 at run time, set by pgxp.cpp recompute_active); 1 = the old calls everywhere. Each
 * inline path writes exactly what pgxp.cpp's out-of-line hook writes for that case (pv_reset / LUI's exact halves), every
 * other case still calls it:
 *   - SLL / SRL / SRA by a constant other than 16, MULT / DIV results, LB / LBU / LWL / LWR: pv_reset (source-independent);
 *   - LUI: both halves exact constants;
 *   - ADDI(U) with a non-zero immediate, ADD(U) / SUB(U) that are no MOVE idiom: pv_reset when cpu-mode is off or no source
 *     shadow is tracked (gen current AND a VX / VY flag), exactly psx_pgxp_alu's own early reset; otherwise the call.
 * Host-only, visual-only (shadows), guest state untouched. Layout = pgxp.cpp's PGXPValue (static_assert there). */
typedef struct PGXP809Value { int32_t x16, y16; uint16_t z, flags; uint32_t value, gen; } PGXP809Value;
extern PGXP809Value *const g_pgxp809_gpr;    /* pgxp.cpp s_gpr (32 GPRs + HI + LO) */
extern uint32_t *const g_pgxp809_genp;       /* pgxp.cpp s_gen */
extern int *const g_pgxp809_cpu_modep;       /* pgxp.cpp s_cpu_mode */
extern PGXP809Value **const g_pgxp809_ramp;  /* pgxp.cpp s_ram (2 MB RAM shadow, lazily allocated) */
static inline void pgxp809_validate(PGXP809Value *pv, uint32_t actual) {   /* = pgxp.cpp pv_validate */
    if (pv->gen != *g_pgxp809_genp) return;
    uint32_t diff = pv->value ^ actual;
    if ((pv->flags & 1u) && (diff & 0x0000FFFFu)) pv->flags &= (uint16_t)~(1u | 4u);
    if ((pv->flags & 2u) && (diff & 0xFFFF0000u)) pv->flags &= (uint16_t)~(2u | 4u);
    pv->value = actual;
}
static inline void pgxp809_reset(uint32_t r, uint32_t v) {
    PGXP809Value *d = &g_pgxp809_gpr[r];
    d->x16 = 0; d->y16 = 0; d->z = 0; d->flags = 0; d->value = v; d->gen = *g_pgxp809_genp;
}
static inline int pgxp809_tracked(uint32_t r) {         /* comp_tracked could be true for some half */
    if (r == 0) return 0;
    const PGXP809Value *p = &g_pgxp809_gpr[r];
    return p->gen == *g_pgxp809_genp && (p->flags & 3u) != 0;
}
/* MOVE idiom: dst = copy of a current source shadow (validated), else reset (= the hook's own move branches) */
static inline void pgxp809_move(uint32_t d, uint32_t s, uint32_t res) {
    if (s != 0 && g_pgxp809_gpr[s].gen == *g_pgxp809_genp) { pgxp809_validate(&g_pgxp809_gpr[s], res); g_pgxp809_gpr[d] = g_pgxp809_gpr[s]; }
    else pgxp809_reset(d, res);
}
#define PGXP809_OP(i)    ((uint32_t)(i) >> 26)
#define PGXP809_RS(i)    (((uint32_t)(i) >> 21) & 31u)
#define PGXP809_RT(i)    (((uint32_t)(i) >> 16) & 31u)
#define PGXP809_RD(i)    (((uint32_t)(i) >> 11) & 31u)
#define PGXP809_FN(i)    ((uint32_t)(i) & 63u)
#define PGXP809_SHA(i)   (((uint32_t)(i) >> 6) & 31u)
#define PGXP809_IMM(i)   ((uint32_t)(i) & 0xFFFFu)
/* source-independent reset (dst register r) */
#define PGXP809_ALU_RESET(i) \
    ((PGXP809_OP(i) == 0u && (PGXP809_FN(i) == 0u || PGXP809_FN(i) == 2u || PGXP809_FN(i) == 3u) && PGXP809_SHA(i) != 16u))
#define PGXP809_ALU_LUI(i)   (PGXP809_OP(i) == 0x0Fu)
#define PGXP809_ALU_ADDI(i)  ((PGXP809_OP(i) == 0x08u || PGXP809_OP(i) == 0x09u) && PGXP809_IMM(i) != 0u)
#define PGXP809_ALU_ADDR(i)  (PGXP809_OP(i) == 0u && PGXP809_FN(i) >= 0x20u && PGXP809_FN(i) <= 0x23u && \
                              !((PGXP809_FN(i) == 0x20u || PGXP809_FN(i) == 0x21u) && (PGXP809_RT(i) == 0u || PGXP809_RS(i) == 0u)))
/* v2 (#328): SPECIAL ops the hook always resets (AND / XOR / NOR / SLT(U) / JALR / undefined): funct not in
 * {SLL..SRAV, MFHI..MTLO, ADD..SUBU, OR}; immediates other than ADDI(U) / ORI / LUI (ANDI / XORI / SLTI(U)); OR / ADD(U) / ADDIU 0
 * MOVE idioms; SLLV / SRLV / SRAV by a run-time amount other than 16; ORI with a non-zero immediate outside cpu-mode or over a
 * non-zero low half */
#define PGXP809_SPEC_RESET(i) (PGXP809_OP(i) == 0u && !(PGXP809_FN(i) <= 7u && PGXP809_FN(i) != 1u && PGXP809_FN(i) != 5u) && \
    !(PGXP809_FN(i) >= 0x10u && PGXP809_FN(i) <= 0x13u) && !(PGXP809_FN(i) >= 0x20u && PGXP809_FN(i) <= 0x23u) && PGXP809_FN(i) != 0x25u)
#define PGXP809_IMM_RESET(i)  (PGXP809_OP(i) != 0u && PGXP809_OP(i) != 0x08u && PGXP809_OP(i) != 0x09u && PGXP809_OP(i) != 0x0Du && \
    PGXP809_OP(i) != 0x0Fu)
#define PGXP809_MOVE_RS(i)    (PGXP809_OP(i) == 0u && (PGXP809_FN(i) == 0x20u || PGXP809_FN(i) == 0x21u || PGXP809_FN(i) == 0x25u) && \
    PGXP809_RT(i) == 0u)
#define PGXP809_MOVE_RT(i)    (PGXP809_OP(i) == 0u && (PGXP809_FN(i) == 0x20u || PGXP809_FN(i) == 0x21u || PGXP809_FN(i) == 0x25u) && \
    PGXP809_RS(i) == 0u && PGXP809_RT(i) != 0u)
#define PGXP809_ADDI_MOVE(i)  ((PGXP809_OP(i) == 0x08u || PGXP809_OP(i) == 0x09u) && PGXP809_IMM(i) == 0u)
#define PGXP809_SHV(i)        (PGXP809_OP(i) == 0u && (PGXP809_FN(i) == 4u || PGXP809_FN(i) == 6u || PGXP809_FN(i) == 7u))
static inline void pgxp809_alu(struct CPUState *cpu, uint32_t i, uint32_t res, uint32_t s1, uint32_t s2) {
    if (PGXP809_ALU_RESET(i)) { if (PGXP809_RD(i)) pgxp809_reset(PGXP809_RD(i), res); return; }
    if (PGXP809_SPEC_RESET(i)) { if (PGXP809_RD(i)) pgxp809_reset(PGXP809_RD(i), res); return; }
    if (PGXP809_IMM_RESET(i))  { if (PGXP809_RT(i)) pgxp809_reset(PGXP809_RT(i), res); return; }
    if (PGXP809_MOVE_RS(i))    { if (PGXP809_RD(i)) pgxp809_move(PGXP809_RD(i), PGXP809_RS(i), res); return; }
    if (PGXP809_MOVE_RT(i))    { if (PGXP809_RD(i)) pgxp809_move(PGXP809_RD(i), PGXP809_RT(i), res); return; }
    if (PGXP809_ADDI_MOVE(i))  { if (PGXP809_RT(i)) pgxp809_move(PGXP809_RT(i), PGXP809_RS(i), res); return; }
    if (PGXP809_SHV(i) && (s2 & 31u) != 16u) { if (PGXP809_RD(i)) pgxp809_reset(PGXP809_RD(i), res); return; }
    if (PGXP809_OP(i) == 0x0Du && PGXP809_IMM(i) != 0u && (!*g_pgxp809_cpu_modep || (s1 & 0xFFFFu) != 0u)) {
        if (PGXP809_RT(i)) pgxp809_reset(PGXP809_RT(i), res);
        return;
    }
    if (PGXP809_ALU_LUI(i)) {
        if (PGXP809_RT(i)) {
            PGXP809Value *d = &g_pgxp809_gpr[PGXP809_RT(i)];
            d->x16 = 0; d->y16 = ((int32_t)res >> 16) * 65536; d->z = 0; d->flags = 3u; d->value = res; d->gen = *g_pgxp809_genp;
        }
        return;
    }
    if (PGXP809_ALU_ADDI(i)) {
        if (!PGXP809_RT(i)) return;
        if (!*g_pgxp809_cpu_modep || !pgxp809_tracked(PGXP809_RS(i))) { pgxp809_reset(PGXP809_RT(i), res); return; }
    } else if (PGXP809_ALU_ADDR(i)) {
        if (!PGXP809_RD(i)) return;
        if (!*g_pgxp809_cpu_modep || (!pgxp809_tracked(PGXP809_RS(i)) && !pgxp809_tracked(PGXP809_RT(i)))) {
            pgxp809_reset(PGXP809_RD(i), res); return;
        }
    }
    psx_pgxp_alu(cpu, i, res, s1, s2);
}
/* v2: LW / SW whose address is main RAM (or a mirror) with the shadow allocated: the hooks' own LW / SW branches */
static inline PGXP809Value *pgxp809_ram(uint32_t addr) {
    uint32_t m = addr & 0x1FFFFFFFu;
    return (m < 0x00800000u && *g_pgxp809_ramp) ? &(*g_pgxp809_ramp)[(m & 0x1FFFFCu) >> 2] : (PGXP809Value *)0;
}
static inline void pgxp809_load(struct CPUState *cpu, uint32_t i, uint32_t addr, uint32_t val) {
    uint32_t op = PGXP809_OP(i), rt = PGXP809_RT(i);
    if (op == 0x20u || op == 0x24u || op == 0x22u || op == 0x26u) { if (rt) pgxp809_reset(rt, val); return; }
    if (op == 0x23u) {
        PGXP809Value *src = pgxp809_ram(addr);
        if (src) {
            if (!rt) return;
            if (src->gen == *g_pgxp809_genp) { pgxp809_validate(src, val); g_pgxp809_gpr[rt] = *src; }
            else pgxp809_reset(rt, val);
            return;
        }
    }
    psx_pgxp_load(cpu, i, addr, val);
}
static inline void pgxp809_store(struct CPUState *cpu, uint32_t i, uint32_t addr, uint32_t val) {
    if (PGXP809_OP(i) == 0x2Bu) {
        PGXP809Value *dst = pgxp809_ram(addr);
        if (dst) {
            uint32_t rt = PGXP809_RT(i);
            if (rt && g_pgxp809_gpr[rt].gen == *g_pgxp809_genp) { pgxp809_validate(&g_pgxp809_gpr[rt], val); *dst = g_pgxp809_gpr[rt]; }
            else { dst->x16 = 0; dst->y16 = 0; dst->z = 0; dst->flags = 0; dst->value = val; dst->gen = *g_pgxp809_genp; }
            return;
        }
    }
    psx_pgxp_store(cpu, i, addr, val);
}
#define PGXP809_LOAD_RESET(i) (PGXP809_OP(i) == 0x20u || PGXP809_OP(i) == 0x24u || PGXP809_OP(i) == 0x22u || PGXP809_OP(i) == 0x26u)
#define PGXP_LOAD(instr, addr, val)              ((void)(g_pgxp_cpu_hooks ? (g_pgxp_cpu_hooks == 2 ? (pgxp809_load(cpu, (instr), (addr), (val)), 0) : \
    (psx_pgxp_load(cpu, (instr), (addr), (val)), 0)) : 0))
#define PGXP_STORE(instr, addr, val)             ((void)(g_pgxp_cpu_hooks ? (g_pgxp_cpu_hooks == 2 ? (pgxp809_store(cpu, (instr), (addr), (val)), 0) : \
    (psx_pgxp_store(cpu, (instr), (addr), (val)), 0)) : 0))
#define PGXP_ALU(instr, res, s1, s2)             ((void)(g_pgxp_cpu_hooks ? (g_pgxp_cpu_hooks == 2 ? (pgxp809_alu(cpu, (instr), (res), (s1), (s2)), 0) : \
    (psx_pgxp_alu(cpu, (instr), (res), (s1), (s2)), 0)) : 0))
#define PGXP_MULDIV(instr, hi, lo, s1, s2)       ((void)(g_pgxp_cpu_hooks ? (g_pgxp_cpu_hooks == 2 ? (pgxp809_reset(32u, (hi)), pgxp809_reset(33u, (lo)), 0) : \
    (psx_pgxp_muldiv(cpu, (instr), (hi), (lo), (s1), (s2)), 0)) : 0))
#define PGXP_COP2(instr, val, addr)              ((void)(g_pgxp_cpu_hooks ? (psx_pgxp_cop2(cpu, (instr), (val), (addr)), 0) : 0))
#else
#define PGXP_LOAD(instr, addr, val)              ((void)(g_pgxp_cpu_hooks ? (psx_pgxp_load(cpu, (instr), (addr), (val)), 0) : 0))
#define PGXP_STORE(instr, addr, val)             ((void)(g_pgxp_cpu_hooks ? (psx_pgxp_store(cpu, (instr), (addr), (val)), 0) : 0))
#define PGXP_ALU(instr, res, s1, s2)             ((void)(g_pgxp_cpu_hooks ? (psx_pgxp_alu(cpu, (instr), (res), (s1), (s2)), 0) : 0))
#define PGXP_MULDIV(instr, hi, lo, s1, s2)       ((void)(g_pgxp_cpu_hooks ? (psx_pgxp_muldiv(cpu, (instr), (hi), (lo), (s1), (s2)), 0) : 0))
#define PGXP_COP2(instr, val, addr)              ((void)(g_pgxp_cpu_hooks ? (psx_pgxp_cop2(cpu, (instr), (val), (addr)), 0) : 0))
#endif
#else
#define PGXP_LOAD(instr, addr, val)              ((void)0)
#define PGXP_STORE(instr, addr, val)             ((void)0)
#define PGXP_ALU(instr, res, s1, s2)             ((void)0)
#define PGXP_MULDIV(instr, hi, lo, s1, s2)       ((void)0)
#define PGXP_COP2(instr, val, addr)              ((void)0)
#endif

#ifdef __cplusplus
}
#endif

#endif /* PGXP_HOOKS_H */
