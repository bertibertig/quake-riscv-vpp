/*
 * Memory map and device registers of the RISC-V VP++ linux*-vp platforms
 * (see third_party/riscv-vp-plusplus/vp/src/platform/linux/linux_main.cpp).
 */
#ifndef BSP_PLATFORM_H
#define BSP_PLATFORM_H

#include <stdint.h>

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

/* RAM */
#define RAM_BASE 0x80000000UL

/* CLINT: mtime runs at 1 MHz (simulated time) */
#define CLINT_BASE 0x02000000UL
#define CLINT_MTIME (CLINT_BASE + 0xBFF8)
#define MTIME_FREQ_HZ 1000000UL

/* SiFive test finisher (poweroff / fail) */
#define TEST_FINISHER_BASE 0x00100000UL
#define TEST_FINISHER_PASS 0x5555
#define TEST_FINISHER_FAIL 0x3333

/* FU540 UART0 (console) */
#define UART0_BASE 0x10010000UL
#define UART_TXDATA 0x00
#define UART_RXDATA 0x04
#define UART_TXCTRL 0x08
#define UART_RXCTRL 0x0C
#define UART_TXDATA_FULL (1u << 31)
#define UART_RXDATA_EMPTY (1u << 31)

/* VNCSimpleFB: 800x480, RGB565, no DMI (every access is a TLM transaction) */
#define FB_BASE 0x11000000UL
#define FB_WIDTH 800
#define FB_HEIGHT 480

/* VNCSimpleInputPtr (IRQ 10) */
#define PTR_BASE 0x12000000UL
#define PTR_CTRL 0x00
#define PTR_WIDTH 0x04
#define PTR_HEIGHT 0x08
#define PTR_X 0x0C
#define PTR_Y 0x10
#define PTR_BUTTONMASK 0x14 /* read pops the next event and latches X/Y */
#define PTR_DATA_AVAIL (1u << 31)

/* VNCSimpleInputKbd (IRQ 11), key codes are Linux input key codes */
#define KBD_BASE 0x12001000UL
#define KBD_CTRL 0x00
#define KBD_KEY 0x04 /* read pops the next event */
#define KBD_DATA_AVAIL (1u << 31)
#define KBD_PRESSED (1u << 0)
#define KBD_CODE_MASK 0x7FFFFFFEu
#define KBD_CODE_SHIFT 1

/* Memory-mapped file ("MRAM root"), passed with --mram-root-image */
#define MRAM_ROOT_BASE 0x40000000UL

#endif /* BSP_PLATFORM_H */
