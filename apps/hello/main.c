/*
 * Phase 1 bring-up test for bare-metal RISC-V VP++ (linux*-vp):
 *  - prints to UART0 via newlib printf
 *  - draws an RGB565 test pattern on the VNC framebuffer
 *  - measures the cost of one full-frame framebuffer write
 *  - echoes keyboard and pointer events until ESC is pressed (or timeout)
 *  - powers off the simulation via the SiFive test finisher
 */
#include <stdio.h>
#include <stdlib.h>

#include "bsp.h"

#define LINUX_KEY_ESC 1
#define IDLE_TIMEOUT_US (60ULL * 1000000ULL) /* simulated time */

static void draw_test_pattern(void) {
	static const uint16_t bars[8] = {
	    RGB565(255, 255, 255), RGB565(255, 255, 0), RGB565(0, 255, 255), RGB565(0, 255, 0),
	    RGB565(255, 0, 255),   RGB565(255, 0, 0),   RGB565(0, 0, 255),   RGB565(0, 0, 0),
	};
	volatile uint16_t *fb = fb_pixels();

	for (int y = 0; y < FB_HEIGHT; y++) {
		for (int x = 0; x < FB_WIDTH; x++) {
			uint16_t c;
			if (y < FB_HEIGHT / 2) {
				c = bars[x * 8 / FB_WIDTH]; /* colour bars */
			} else if (y < FB_HEIGHT * 3 / 4) {
				int v = x * 255 / (FB_WIDTH - 1); /* grey ramp */
				c = RGB565(v, v, v);
			} else {
				int r = x * 255 / (FB_WIDTH - 1); /* red/blue ramp */
				int b = (y - FB_HEIGHT * 3 / 4) * 255 / (FB_HEIGHT / 4 - 1);
				c = RGB565(r, 0, b);
			}
			/* 1-pixel white border to check for off-by-one in the geometry */
			if (x == 0 || y == 0 || x == FB_WIDTH - 1 || y == FB_HEIGHT - 1) c = RGB565(255, 255, 255);
			fb[y * FB_WIDTH + x] = c;
		}
	}
}

static void measure(const char *name, void (*fn)(void)) {
	uint64_t t0 = time_us(), c0 = read_cycle(), i0 = read_instret();
	fn();
	uint64_t t1 = time_us(), c1 = read_cycle(), i1 = read_instret();
	printf("[measure] %-24s sim_time=%8llu us  cycles=%10llu  instret=%10llu\n", name,
	       (unsigned long long)(t1 - t0), (unsigned long long)(c1 - c0), (unsigned long long)(i1 - i0));
}

static void fill_black(void) { fb_fill(RGB565(0, 0, 0)); }

int main(void) {
	uart_init();
	printf("\nHello from bare-metal RISC-V VP++ (RV%d)!\n", __riscv_xlen);

	measure("fb_fill (32-bit stores)", fill_black);
	measure("test pattern (16-bit)", draw_test_pattern);

	input_init();
	printf("Connect a VNC viewer (e.g. vncviewer localhost:5900).\n");
	printf("Keyboard and pointer events are echoed here. Press ESC to quit.\n");

	uint64_t last_event = time_us();
	for (;;) {
		uint32_t code, buttons;
		int pressed;
		int32_t x, y;

		if (kbd_poll(&code, &pressed)) {
			printf("[kbd] code=%3u %s\n", (unsigned)code, pressed ? "down" : "up");
			last_event = time_us();
			if (code == LINUX_KEY_ESC && pressed) break;
		}
		if (ptr_poll(&x, &y, &buttons)) {
			printf("[ptr] x=%4d y=%4d buttons=0x%x\n", (int)x, (int)y, (unsigned)buttons);
			last_event = time_us();
		}
		if (time_us() - last_event > IDLE_TIMEOUT_US) {
			printf("No input for %llu s (simulated time), exiting.\n",
			       (unsigned long long)(IDLE_TIMEOUT_US / 1000000));
			break;
		}
	}

	printf("Bye.\n");
	return 0;
}
