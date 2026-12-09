/*
 * Machine-mode trap handler.
 *
 * RISC-V allows the execution environment to trap misaligned loads/stores
 * instead of executing them, and RISC-V VP++ does so. Compiled code (e.g. the
 * word-wise string functions of newlib) may still issue them, so - like OpenSBI
 * on real hardware - we emulate misaligned integer and floating-point loads and
 * stores (including compressed forms) byte by byte. All other traps are fatal.
 */
#include <stdint.h>
#include <stdio.h>

#include "bsp.h"

#define CAUSE_MISALIGNED_LOAD 4
#define CAUSE_MISALIGNED_STORE 6

volatile uint64_t bsp_misaligned_loads;
volatile uint64_t bsp_misaligned_stores;

static inline uintptr_t read_csr_mepc(void) {
	uintptr_t v;
	__asm__ volatile("csrr %0, mepc" : "=r"(v));
	return v;
}
static inline void write_csr_mepc(uintptr_t v) { __asm__ volatile("csrw mepc, %0" ::"r"(v)); }
static inline uintptr_t read_csr_mcause(void) {
	uintptr_t v;
	__asm__ volatile("csrr %0, mcause" : "=r"(v));
	return v;
}
static inline uintptr_t read_csr_mtval(void) {
	uintptr_t v;
	__asm__ volatile("csrr %0, mtval" : "=r"(v));
	return v;
}

/* ---- floating-point register access via an aligned bounce buffer ---- */

#define FCASE(op, n) \
	case n:          \
		__asm__ volatile(op " f" #n ", 0(%0)" ::"r"(p) : "memory"); \
		break;
#define FSWITCH(op)                                                                                  \
	switch (r) {                                                                                     \
		FCASE(op, 0) FCASE(op, 1) FCASE(op, 2) FCASE(op, 3) FCASE(op, 4) FCASE(op, 5) FCASE(op, 6)   \
		FCASE(op, 7) FCASE(op, 8) FCASE(op, 9) FCASE(op, 10) FCASE(op, 11) FCASE(op, 12)             \
		FCASE(op, 13) FCASE(op, 14) FCASE(op, 15) FCASE(op, 16) FCASE(op, 17) FCASE(op, 18)          \
		FCASE(op, 19) FCASE(op, 20) FCASE(op, 21) FCASE(op, 22) FCASE(op, 23) FCASE(op, 24)          \
		FCASE(op, 25) FCASE(op, 26) FCASE(op, 27) FCASE(op, 28) FCASE(op, 29) FCASE(op, 30)          \
		FCASE(op, 31)                                                                                \
	}

static void freg_load(int r, int len, const uint64_t *p) {
	if (len == 4) {
		FSWITCH("flw")
	} else {
		FSWITCH("fld")
	}
}

static void freg_store(int r, int len, uint64_t *p) {
	if (len == 4) {
		FSWITCH("fsw")
	} else {
		FSWITCH("fsd")
	}
}

/* ---- instruction decoding ---- */

struct mem_op {
	int is_store;
	int is_fp;
	int is_unsigned;
	int len;  /* bytes */
	int reg;  /* rd (load) or rs2 (store) */
	int rs1;
	intptr_t imm;
	int insn_len;
};

static int decode(uintptr_t pc, struct mem_op *op) {
	uint32_t lo = *(volatile uint16_t *)pc;
	op->is_fp = op->is_unsigned = 0;

	if ((lo & 3) == 3) {
		uint32_t insn = lo | ((uint32_t)*(volatile uint16_t *)(pc + 2) << 16);
		uint32_t opcode = insn & 0x7F, f3 = (insn >> 12) & 7;
		op->insn_len = 4;
		op->rs1 = (insn >> 15) & 31;
		switch (opcode) {
		case 0x03: /* LOAD */
		case 0x07: /* LOAD-FP */
			op->is_store = 0;
			op->is_fp = opcode == 0x07;
			op->reg = (insn >> 7) & 31;
			op->imm = (int32_t)insn >> 20;
			op->len = 1 << (f3 & 3);
			op->is_unsigned = !op->is_fp && (f3 & 4);
			return 1;
		case 0x23: /* STORE */
		case 0x27: /* STORE-FP */
			op->is_store = 1;
			op->is_fp = opcode == 0x27;
			op->reg = (insn >> 20) & 31;
			op->imm = (((int32_t)insn >> 25) << 5) | ((insn >> 7) & 31);
			op->len = 1 << (f3 & 3);
			return 1;
		default:
			return 0;
		}
	}

	/* compressed */
	uint32_t q = lo & 3, f3 = lo >> 13;
	op->insn_len = 2;
	if (q == 0) {
		op->rs1 = ((lo >> 7) & 7) + 8;
		op->reg = ((lo >> 2) & 7) + 8;
		uint32_t off_w = ((lo >> 7) & 0x38) | ((lo >> 4) & 4) | ((lo << 1) & 0x40);  /* lw/sw/flw/fsw */
		uint32_t off_d = ((lo >> 7) & 0x38) | ((lo << 1) & 0xC0);                    /* ld/sd/fld/fsd */
		switch (f3) {
		case 1: op->is_store = 0; op->is_fp = 1; op->len = 8; op->imm = off_d; return 1; /* c.fld */
		case 2: op->is_store = 0; op->len = 4; op->imm = off_w; return 1;                /* c.lw */
		case 5: op->is_store = 1; op->is_fp = 1; op->len = 8; op->imm = off_d; return 1; /* c.fsd */
		case 6: op->is_store = 1; op->len = 4; op->imm = off_w; return 1;                /* c.sw */
#if __riscv_xlen == 64
		case 3: op->is_store = 0; op->len = 8; op->imm = off_d; return 1; /* c.ld */
		case 7: op->is_store = 1; op->len = 8; op->imm = off_d; return 1; /* c.sd */
#else
		case 3: op->is_store = 0; op->is_fp = 1; op->len = 4; op->imm = off_w; return 1; /* c.flw */
		case 7: op->is_store = 1; op->is_fp = 1; op->len = 4; op->imm = off_w; return 1; /* c.fsw */
#endif
		default: return 0;
		}
	}
	if (q == 2) {
		op->rs1 = 2; /* sp */
		uint32_t ld_w = ((lo >> 7) & 0x20) | ((lo >> 2) & 0x1C) | ((lo << 4) & 0xC0);  /* lwsp/flwsp */
		uint32_t ld_d = ((lo >> 7) & 0x20) | ((lo >> 2) & 0x18) | ((lo << 4) & 0x1C0); /* ldsp/fldsp */
		uint32_t st_w = ((lo >> 7) & 0x3C) | ((lo >> 1) & 0xC0);                       /* swsp/fswsp */
		uint32_t st_d = ((lo >> 7) & 0x38) | ((lo >> 1) & 0x1C0);                      /* sdsp/fsdsp */
		int rd = (lo >> 7) & 31, rs2 = (lo >> 2) & 31;
		switch (f3) {
		case 1: op->is_store = 0; op->is_fp = 1; op->len = 8; op->reg = rd; op->imm = ld_d; return 1;  /* c.fldsp */
		case 2: op->is_store = 0; op->len = 4; op->reg = rd; op->imm = ld_w; return 1;                 /* c.lwsp */
		case 5: op->is_store = 1; op->is_fp = 1; op->len = 8; op->reg = rs2; op->imm = st_d; return 1; /* c.fsdsp */
		case 6: op->is_store = 1; op->len = 4; op->reg = rs2; op->imm = st_w; return 1;                /* c.swsp */
#if __riscv_xlen == 64
		case 3: op->is_store = 0; op->len = 8; op->reg = rd; op->imm = ld_d; return 1;  /* c.ldsp */
		case 7: op->is_store = 1; op->len = 8; op->reg = rs2; op->imm = st_d; return 1; /* c.sdsp */
#else
		case 3: op->is_store = 0; op->is_fp = 1; op->len = 4; op->reg = rd; op->imm = ld_w; return 1;  /* c.flwsp */
		case 7: op->is_store = 1; op->is_fp = 1; op->len = 4; op->reg = rs2; op->imm = st_w; return 1; /* c.fswsp */
#endif
		default: return 0;
		}
	}
	return 0;
}

static int emulate_misaligned(uintptr_t *frame, uintptr_t mepc) {
	struct mem_op op;
	if (!decode(mepc, &op)) return 0;

	volatile uint8_t *addr = (volatile uint8_t *)(frame[op.rs1] + op.imm);
	uint64_t val = 0;

	if (op.is_store) {
		if (op.is_fp)
			freg_store(op.reg, op.len, &val);
		else
			val = frame[op.reg];
		for (int i = 0; i < op.len; i++) addr[i] = (uint8_t)(val >> (8 * i));
		bsp_misaligned_stores++;
	} else {
		for (int i = 0; i < op.len; i++) val |= (uint64_t)addr[i] << (8 * i);
		if (op.is_fp) {
			freg_load(op.reg, op.len, &val);
		} else if (op.reg != 0) {
			if (!op.is_unsigned && op.len < (int)sizeof(uintptr_t)) {
				int shift = 64 - 8 * op.len;
				val = (uint64_t)((int64_t)(val << shift) >> shift); /* sign extend */
			}
			frame[op.reg] = (uintptr_t)val;
		}
		bsp_misaligned_loads++;
	}
	write_csr_mepc(mepc + op.insn_len);
	return 1;
}

void bsp_trap_handler(uintptr_t *frame) {
	uintptr_t mcause = read_csr_mcause();
	uintptr_t mepc = read_csr_mepc();

	if ((mcause == CAUSE_MISALIGNED_LOAD || mcause == CAUSE_MISALIGNED_STORE) && emulate_misaligned(frame, mepc))
		return;

	printf("\n*** TRAP: mcause=0x%lx mepc=0x%lx mtval=0x%lx sp=0x%lx ra=0x%lx\n", (unsigned long)mcause,
	       (unsigned long)mepc, (unsigned long)read_csr_mtval(), (unsigned long)frame[2], (unsigned long)frame[1]);
	bsp_poweroff(1);
}
