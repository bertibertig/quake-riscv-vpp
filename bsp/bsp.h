/*
 * Bare-metal board support for RISC-V VP++ linux*-vp.
 */
#ifndef BSP_BSP_H
#define BSP_BSP_H

#include <stdint.h>

#include "platform.h"

/* ---- UART console ---- */
void uart_init(void);
void uart_putc(char c);
int uart_getc(void); /* -1 if no character available */

/* ---- time ---- */

/*
 * Simulated time in us, read via the "time" CSR (rdtime).
 * We do not read the CLINT mtime register over the bus: in VP++ that path adds
 * the ISS-local quantum offset and is not monotonic with large TLM quanta
 * (see docs/milestones.md, M6). The CSR path is monotonic; its resolution is
 * limited by the TLM quantum.
 */
static inline uint64_t time_us(void) {
#if __riscv_xlen == 64
	uint64_t t;
	__asm__ volatile("rdtime %0" : "=r"(t));
	return t;
#else
	uint32_t hi, lo, hi2;
	do {
		__asm__ volatile("rdtimeh %0" : "=r"(hi));
		__asm__ volatile("rdtime %0" : "=r"(lo));
		__asm__ volatile("rdtimeh %0" : "=r"(hi2));
	} while (hi != hi2);
	return ((uint64_t)hi << 32) | lo;
#endif
}

/* the same value read from the CLINT over the bus (kept for comparison) */
static inline uint64_t time_us_mmio(void) {
	uint32_t hi, lo;
	do {
		hi = REG32(CLINT_MTIME + 4);
		lo = REG32(CLINT_MTIME);
	} while (hi != REG32(CLINT_MTIME + 4));
	return ((uint64_t)hi << 32) | lo;
}

static inline uint64_t read_cycle(void) {
#if __riscv_xlen == 64
	uint64_t c;
	__asm__ volatile("rdcycle %0" : "=r"(c));
	return c;
#else
	uint32_t hi, lo;
	do {
		__asm__ volatile("rdcycleh %0" : "=r"(hi));
		__asm__ volatile("rdcycle %0" : "=r"(lo));
		uint32_t hi2;
		__asm__ volatile("rdcycleh %0" : "=r"(hi2));
		if (hi == hi2) break;
	} while (1);
	return ((uint64_t)hi << 32) | lo;
#endif
}

static inline uint64_t read_instret(void) {
#if __riscv_xlen == 64
	uint64_t c;
	__asm__ volatile("rdinstret %0" : "=r"(c));
	return c;
#else
	uint32_t hi, lo;
	do {
		__asm__ volatile("rdinstreth %0" : "=r"(hi));
		__asm__ volatile("rdinstret %0" : "=r"(lo));
		uint32_t hi2;
		__asm__ volatile("rdinstreth %0" : "=r"(hi2));
		if (hi == hi2) break;
	} while (1);
	return ((uint64_t)hi << 32) | lo;
#endif
}

/* ---- framebuffer (RGB565) ---- */
#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

static inline volatile uint16_t *fb_pixels(void) { return (volatile uint16_t *)FB_BASE; }
void fb_fill(uint16_t color);

/* ---- input ---- */
void input_init(void);
/* returns 1 and fills code/pressed if a key event was available */
int kbd_poll(uint32_t *code, int *pressed);
/* returns 1 and fills x/y/buttons if a pointer event was available */
int ptr_poll(int32_t *x, int32_t *y, uint32_t *buttons);

/* ---- simulation control ---- */
void __attribute__((noreturn)) bsp_poweroff(int code);

#endif /* BSP_BSP_H */
