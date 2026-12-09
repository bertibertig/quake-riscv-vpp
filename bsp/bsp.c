/*
 * Device drivers: UART, framebuffer, keyboard/pointer, test finisher.
 */
#include "bsp.h"

#include <stdio.h>

/* ---- UART ---- */

void uart_init(void) {
	REG32(UART0_BASE + UART_TXCTRL) = 1; /* txen */
	REG32(UART0_BASE + UART_RXCTRL) = 1; /* rxen */
}

void uart_putc(char c) {
	while (REG32(UART0_BASE + UART_TXDATA) & UART_TXDATA_FULL)
		;
	REG32(UART0_BASE + UART_TXDATA) = (uint8_t)c;
}

int uart_getc(void) {
	uint32_t v = REG32(UART0_BASE + UART_RXDATA);
	if (v & UART_RXDATA_EMPTY) return -1;
	return (int)(v & 0xFF);
}

/* ---- framebuffer ---- */

void fb_fill(uint16_t color) {
	/* two pixels per 32-bit store halves the number of TLM transactions */
	volatile uint32_t *p = (volatile uint32_t *)FB_BASE;
	uint32_t v = ((uint32_t)color << 16) | color;
	for (int i = 0; i < FB_WIDTH * FB_HEIGHT / 2; i++) p[i] = v;
}

/* ---- input ---- */

void input_init(void) {
	/* any write to ctrl resets the event fifo; bit 0 enables the device */
	REG32(KBD_BASE + KBD_CTRL) = 1;
	REG32(PTR_BASE + PTR_CTRL) = 1;
}

int kbd_poll(uint32_t *code, int *pressed) {
	uint32_t v = REG32(KBD_BASE + KBD_KEY);
	if (!(v & KBD_DATA_AVAIL)) return 0;
	*code = (v & KBD_CODE_MASK) >> KBD_CODE_SHIFT;
	*pressed = (v & KBD_PRESSED) != 0;
	return 1;
}

int ptr_poll(int32_t *x, int32_t *y, uint32_t *buttons) {
	uint32_t v = REG32(PTR_BASE + PTR_BUTTONMASK);
	if (!(v & PTR_DATA_AVAIL)) return 0;
	*buttons = v & ~PTR_DATA_AVAIL;
	*x = (int32_t)REG32(PTR_BASE + PTR_X);
	*y = (int32_t)REG32(PTR_BASE + PTR_Y);
	return 1;
}

/* ---- simulation control ---- */

void bsp_poweroff(int code) {
	if (code == 0)
		REG32(TEST_FINISHER_BASE) = TEST_FINISHER_PASS;
	else
		REG32(TEST_FINISHER_BASE) = ((uint32_t)code << 16) | TEST_FINISHER_FAIL;
	for (;;) __asm__ volatile("wfi");
}

/* ---- fatal trap handler (called from crt0.S) ---- */

void bsp_trap_handler(uintptr_t mcause, uintptr_t mepc, uintptr_t mtval, uintptr_t *frame) {
	(void)frame;
	printf("\n*** TRAP: mcause=0x%lx mepc=0x%lx mtval=0x%lx\n", (unsigned long)mcause, (unsigned long)mepc,
	       (unsigned long)mtval);
	bsp_poweroff(1);
}
