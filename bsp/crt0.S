/*
 * Bare-metal startup code for RISC-V VP++ (RV32 and RV64).
 * Hart 0 runs the program, all other harts are parked.
 */

#if __riscv_xlen == 64
#define REG_S sd
#define REG_L ld
#define REG_SIZE 8
#else
#define REG_S sw
#define REG_L lw
#define REG_SIZE 4
#endif

	.section .text.init, "ax"
	.globl _start
_start:
	/* park all harts except hart 0 */
	csrr t0, mhartid
	bnez t0, park

	/* global pointer (must not be relaxed against itself) */
	.option push
	.option norelax
	la gp, __global_pointer$
	.option pop

	la sp, __stack_top

	/* trap vector */
	la t0, trap_entry
	csrw mtvec, t0

	/* disable interrupts for now, enable FPU (mstatus.FS = Initial) */
	csrw mie, zero
	li t0, (1 << 13)
	csrs mstatus, t0
	csrwi fcsr, 0

	/* clear .bss */
	la t0, __bss_start
	la t1, __bss_end
1:	bgeu t0, t1, 2f
	sw zero, 0(t0)
	addi t0, t0, 4
	j 1b
2:
	/* run static constructors, then main(0, NULL) */
	call __libc_init_array
	li a0, 0
	li a1, 0
	call main
	call exit
	j park

park:
	wfi
	j park

/*
 * Trap entry: save all integer registers in a frame on the stack
 * (frame[i] = x[i], frame[2] = sp before the trap), call
 *     void bsp_trap_handler(uintptr_t *frame)
 * and restore the (possibly modified) registers. mepc is updated by the handler.
 */
	.align 4
	.globl trap_entry
trap_entry:
	addi sp, sp, -32 * REG_SIZE
	REG_S x1, 1 * REG_SIZE(sp)
	REG_S x3, 3 * REG_SIZE(sp)
	REG_S x4, 4 * REG_SIZE(sp)
	REG_S x5, 5 * REG_SIZE(sp)
	REG_S x6, 6 * REG_SIZE(sp)
	REG_S x7, 7 * REG_SIZE(sp)
	REG_S x8, 8 * REG_SIZE(sp)
	REG_S x9, 9 * REG_SIZE(sp)
	REG_S x10, 10 * REG_SIZE(sp)
	REG_S x11, 11 * REG_SIZE(sp)
	REG_S x12, 12 * REG_SIZE(sp)
	REG_S x13, 13 * REG_SIZE(sp)
	REG_S x14, 14 * REG_SIZE(sp)
	REG_S x15, 15 * REG_SIZE(sp)
	REG_S x16, 16 * REG_SIZE(sp)
	REG_S x17, 17 * REG_SIZE(sp)
	REG_S x18, 18 * REG_SIZE(sp)
	REG_S x19, 19 * REG_SIZE(sp)
	REG_S x20, 20 * REG_SIZE(sp)
	REG_S x21, 21 * REG_SIZE(sp)
	REG_S x22, 22 * REG_SIZE(sp)
	REG_S x23, 23 * REG_SIZE(sp)
	REG_S x24, 24 * REG_SIZE(sp)
	REG_S x25, 25 * REG_SIZE(sp)
	REG_S x26, 26 * REG_SIZE(sp)
	REG_S x27, 27 * REG_SIZE(sp)
	REG_S x28, 28 * REG_SIZE(sp)
	REG_S x29, 29 * REG_SIZE(sp)
	REG_S x30, 30 * REG_SIZE(sp)
	REG_S x31, 31 * REG_SIZE(sp)
	addi t0, sp, 32 * REG_SIZE
	REG_S t0, 2 * REG_SIZE(sp)
	REG_S zero, 0(sp)

	mv a0, sp
	call bsp_trap_handler

	REG_L x1, 1 * REG_SIZE(sp)
	REG_L x3, 3 * REG_SIZE(sp)
	REG_L x4, 4 * REG_SIZE(sp)
	REG_L x5, 5 * REG_SIZE(sp)
	REG_L x6, 6 * REG_SIZE(sp)
	REG_L x7, 7 * REG_SIZE(sp)
	REG_L x8, 8 * REG_SIZE(sp)
	REG_L x9, 9 * REG_SIZE(sp)
	REG_L x10, 10 * REG_SIZE(sp)
	REG_L x11, 11 * REG_SIZE(sp)
	REG_L x12, 12 * REG_SIZE(sp)
	REG_L x13, 13 * REG_SIZE(sp)
	REG_L x14, 14 * REG_SIZE(sp)
	REG_L x15, 15 * REG_SIZE(sp)
	REG_L x16, 16 * REG_SIZE(sp)
	REG_L x17, 17 * REG_SIZE(sp)
	REG_L x18, 18 * REG_SIZE(sp)
	REG_L x19, 19 * REG_SIZE(sp)
	REG_L x20, 20 * REG_SIZE(sp)
	REG_L x21, 21 * REG_SIZE(sp)
	REG_L x22, 22 * REG_SIZE(sp)
	REG_L x23, 23 * REG_SIZE(sp)
	REG_L x24, 24 * REG_SIZE(sp)
	REG_L x25, 25 * REG_SIZE(sp)
	REG_L x26, 26 * REG_SIZE(sp)
	REG_L x27, 27 * REG_SIZE(sp)
	REG_L x28, 28 * REG_SIZE(sp)
	REG_L x29, 29 * REG_SIZE(sp)
	REG_L x30, 30 * REG_SIZE(sp)
	REG_L x31, 31 * REG_SIZE(sp)
	REG_L sp, 2 * REG_SIZE(sp)
	mret
