/*
 * Bare-metal startup code for RISC-V VP++ (RV32 and RV64).
 * Hart 0 runs the program, all other harts are parked.
 */

#if __riscv_xlen == 64
#define REG_S sd
#define REG_SIZE 8
#else
#define REG_S sw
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
 * Minimal trap entry: save the caller-saved state on the stack and call
 * the C handler. The handler currently never returns (fatal traps only).
 */
	.align 4
	.globl trap_entry
trap_entry:
	addi sp, sp, -16 * REG_SIZE
	REG_S ra, 0 * REG_SIZE(sp)
	REG_S a0, 1 * REG_SIZE(sp)
	REG_S a1, 2 * REG_SIZE(sp)
	csrr a0, mcause
	csrr a1, mepc
	csrr a2, mtval
	mv a3, sp
	call bsp_trap_handler
	j park
