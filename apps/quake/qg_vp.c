/*
 * quakegeneric platform layer for bare-metal RISC-V VP++ (linux*-vp).
 *
 *  - video : 8-bit frame (default 320x240, "-qgres WxH" up to 800x480) -> RGB565, scaled 2x if that fits
 *            (320x240 -> 640x480, 400x240 -> 800x480), else 1x, centred on the 800x480 VNC framebuffer;
 *            by the CPU (default) or by the palette blitter of the patched VP ("-qgblit");
 *            "-qgspan": textured and z spans drawn by the span unit of the patched VP (spanunit.c),
 *            "-qgsurf": in addition the unit builds the lit surfaces of the surface cache
 *  - input : VNC keyboard (Linux key codes) and VNC pointer (absolute -> relative motion)
 *  - time  : "time" CSR; on the linux VPs this is host wall-clock time (LWRT_CLINT),
 *            so the game runs at real-time speed. Simulated time: see -qgexit.
 *  - files : QVFS image in MRAM (bsp/mramfs.c), optional command line in "quake.args"
 *
 * Copyright (C) 2026 the project authors. GPL-2.0-or-later (like the Quake source).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bsp.h"
#include "mramfs.h"
#include "quakedef.h"
#include "quakegeneric.h"
#include "spanunit.h"

/* ------------------------------------------------------------------ video */

/* rendering resolution (apps/quake/engine/vid_null.c allocates the buffers) and its place on the framebuffer */
extern int qg_res_width, qg_res_height;
#define SRC_W qg_res_width
#define SRC_H qg_res_height
static int SCALE = 2, DST_X0, DST_Y0;

static void video_setup(void) {
	SCALE = (SRC_W * 2 <= FB_WIDTH && SRC_H * 2 <= FB_HEIGHT) ? 2 : 1;
	DST_X0 = (FB_WIDTH - SRC_W * SCALE) / 2;
	DST_Y0 = (FB_HEIGHT - SRC_H * SCALE) / 2;
}

/* palette entry duplicated into both halves: one 32-bit store writes two (identical) pixels */
static uint32_t pal_rgb565x2[256];

/*
 * Palette blitter (DMA device added to VP++ by patches/riscv-vp-plusplus/0002-*):
 * converts the 8-bit frame via its palette RAM and writes the 2x scaled picture to the framebuffer.
 * Enabled with "-qgblit" (an unpatched VP has no device at this address).
 */
#define BLIT_BASE 0x13000000u
#define BLIT_REG(off) (*(volatile uint32_t *)(BLIT_BASE + (off)))
#define BLIT_CTRL BLIT_REG(0x000)
#define BLIT_STATUS BLIT_REG(0x004)
#define BLIT_SRC BLIT_REG(0x008)
#define BLIT_SRC_STRIDE BLIT_REG(0x00C)
#define BLIT_WIDTH BLIT_REG(0x010)
#define BLIT_HEIGHT BLIT_REG(0x014)
#define BLIT_DST BLIT_REG(0x018)
#define BLIT_DST_STRIDE BLIT_REG(0x01C)
#define BLIT_SCALE BLIT_REG(0x020)
#define BLIT_PALETTE(i) BLIT_REG(0x400 + 4 * (i))
static int use_blitter;
static int blit_palette_dirty = 1;

uint64_t qg_frames;       /* frames presented */
uint64_t qg_blit_time_us; /* wall-clock time spent in QG_DrawFrame (time CSR) */

/* periodic statistics on the UART ("-qgstats N": every N frames) */
static int stats_interval;
/* "-qgcrc": hash of every frame during a timedemo, printed at the end (regression test for the renderer) */
static int frame_hash_enabled;
static uint32_t frame_hash = 2166136261u;
static uint32_t frame_hash_frames;
static int exit_after_timedemo;
static int exit_at_timedemo_start;
static uint64_t stats_t0, stats_i0, stats_c0, stats_b0, stats_f0;
extern volatile uint64_t bsp_misaligned_loads, bsp_misaligned_stores;

static void stats_print(void) {
	uint64_t t = time_us(), in = read_instret(), cy = read_cycle();
	uint64_t f = qg_frames - stats_f0;
	if (f == 0) return;
	printf("[qgstats] frames=%llu wall_ms=%llu blit_wall_ms=%llu minstr=%llu mcycles=%llu misaligned=%llu/%llu\n",
	       (unsigned long long)f, (unsigned long long)((t - stats_t0) / 1000),
	       (unsigned long long)((qg_blit_time_us - stats_b0) / 1000), (unsigned long long)((in - stats_i0) / 1000000),
	       (unsigned long long)((cy - stats_c0) / 1000000), (unsigned long long)bsp_misaligned_loads,
	       (unsigned long long)bsp_misaligned_stores);
	stats_t0 = t;
	stats_i0 = in;
	stats_c0 = cy;
	stats_b0 = qg_blit_time_us;
	stats_f0 = qg_frames;
}

void QG_SetPalette(unsigned char palette[768]) {
	for (int i = 0; i < 256; i++) {
		uint16_t c = RGB565(palette[i * 3 + 0], palette[i * 3 + 1], palette[i * 3 + 2]);
		pal_rgb565x2[i] = ((uint32_t)c << 16) | c;
	}
	blit_palette_dirty = 1;
}

static void blit_hw(const uint8_t *src) {
	/* asynchronous: the previous blit reads the other page (apps/quake/engine/vid_null.c), wait for it
	 * only now, before the next one is started */
	while (BLIT_STATUS & 1) {
	}
	if (blit_palette_dirty) {
		for (int i = 0; i < 256; i++) BLIT_PALETTE(i) = pal_rgb565x2[i] & 0xffff;
		blit_palette_dirty = 0;
	}
	BLIT_SRC = (uint32_t)(uintptr_t)src;
	BLIT_SRC_STRIDE = SRC_W;
	BLIT_WIDTH = SRC_W;
	BLIT_HEIGHT = SRC_H;
	BLIT_DST = FB_BASE + (DST_Y0 * FB_WIDTH + DST_X0) * 2;
	BLIT_DST_STRIDE = FB_WIDTH * 2;
	BLIT_SCALE = SCALE;
	BLIT_CTRL = 1;
}

static void hash_frame(const void *pixels) {
	/* the first frames still show the console (with the build time "Exe: ..."), skip them */
	static int skip = 30;
	if (skip > 0) {
		skip--;
		return;
	}
	const uint32_t *w = pixels;
	uint32_t h = frame_hash;
	for (int i = 0; i < SRC_W * SRC_H / 4; i++) h = (h ^ w[i]) * 16777619u;
	frame_hash = h;
	frame_hash_frames++;
}

void QG_DrawFrame(void *pixels) {
	uint64_t t0 = time_us();
	const uint8_t *src = pixels;
	if (frame_hash_enabled && cls.timedemo) hash_frame(pixels);
	if (use_blitter) blit_hw(src);
	else if (SCALE == 2) for (int y = 0; y < SRC_H; y++) {
		volatile uint32_t *row0 = (volatile uint32_t *)(FB_BASE + ((DST_Y0 + y * 2) * FB_WIDTH + DST_X0) * 2);
		volatile uint32_t *row1 = row0 + FB_WIDTH / 2;
		for (int x = 0; x < SRC_W; x++) {
			uint32_t v = pal_rgb565x2[src[x]];
			row0[x] = v;
			row1[x] = v;
		}
		src += SRC_W;
	}
	else for (int y = 0; y < SRC_H; y++) {
		/* 1x: two pixels per 32-bit store */
		volatile uint32_t *row = (volatile uint32_t *)(FB_BASE + ((DST_Y0 + y) * FB_WIDTH + DST_X0) * 2);
		for (int x = 0; x < SRC_W / 2; x++)
			row[x] = (pal_rgb565x2[src[2 * x]] & 0xffff) | (pal_rgb565x2[src[2 * x + 1]] << 16);
		src += SRC_W;
	}
	qg_blit_time_us += time_us() - t0;
	qg_frames++;
	if (stats_interval && qg_frames % stats_interval == 0) stats_print();

	/*
	 * "-qgexit": power off the VP when a timedemo has finished. The VP then prints the
	 * SystemC simulation time, which is the only source of *simulated* time on the
	 * linux VPs (their CLINT mtime is host wall-clock time).
	 */
	static int timedemo_seen;
	if (cls.timedemo) {
		timedemo_seen = 1;
		/* "-qgexitstart": power off when the timed interval of the timedemo begins
		 * (td_starttime is set at the second demo frame), used as the reference run */
		if (exit_at_timedemo_start && cls.td_starttime != 0) {
			printf("[qgexitstart] instret=%llu cycles=%llu\n", (unsigned long long)read_instret(),
			       (unsigned long long)read_cycle());
			exit(0);
		}
	} else if (timedemo_seen && exit_after_timedemo) {
		if (frame_hash_enabled)
			printf("[qgcrc] frames=%lu hash=%08lx\n", (unsigned long)frame_hash_frames, (unsigned long)frame_hash);
		printf("[qgexit] instret=%llu cycles=%llu\n", (unsigned long long)read_instret(),
		       (unsigned long long)read_cycle());
		exit(0);
	}
}

/* ------------------------------------------------------------------ input */

/* Linux input key codes -> Quake key codes */
static int linux_to_quake_key(uint32_t code) {
	static const char row_num[] = "1234567890-=";     /* KEY_1 (2) .. KEY_EQUAL (13) */
	static const char row_q[] = "qwertyuiop[]";       /* KEY_Q (16) .. KEY_RIGHTBRACE (27) */
	static const char row_a[] = "asdfghjkl;'`";       /* KEY_A (30) .. KEY_GRAVE (41) */
	static const char row_z[] = "\\zxcvbnm,./";       /* KEY_BACKSLASH (43) .. KEY_SLASH (53) */

	if (code >= 2 && code <= 13) return row_num[code - 2];
	if (code >= 16 && code <= 27) return row_q[code - 16];
	if (code >= 30 && code <= 41) return row_a[code - 30];
	if (code >= 43 && code <= 53) return row_z[code - 43];
	if (code >= 59 && code <= 68) return K_F1 + (int)(code - 59); /* F1..F10 */

	switch (code) {
	case 1: return K_ESCAPE;
	case 14: return K_BACKSPACE;
	case 15: return K_TAB;
	case 28: return K_ENTER;
	case 96: return K_ENTER; /* keypad enter */
	case 29: case 97: return K_CTRL;
	case 42: case 54: return K_SHIFT;
	case 56: case 100: return K_ALT;
	case 57: return K_SPACE;
	case 87: return K_F11;
	case 88: return K_F12;
	case 102: return K_HOME;
	case 103: return K_UPARROW;
	case 104: return K_PGUP;
	case 105: return K_LEFTARROW;
	case 106: return K_RIGHTARROW;
	case 107: return K_END;
	case 108: return K_DOWNARROW;
	case 109: return K_PGDN;
	case 110: return K_INS;
	case 111: return K_DEL;
	case 119: return K_PAUSE;
	default: return 0;
	}
}

#define KEYBUF 64
static int keybuf_key[KEYBUF], keybuf_down[KEYBUF];
static int keybuf_head, keybuf_len;

static void key_push(int key, int down) {
	if (key <= 0 || keybuf_len == KEYBUF) return;
	int i = (keybuf_head + keybuf_len) % KEYBUF;
	keybuf_key[i] = key;
	keybuf_down[i] = down;
	keybuf_len++;
}

static int mouse_dx, mouse_dy;
static int ptr_valid, ptr_last_x, ptr_last_y;
static uint32_t ptr_last_buttons;

/* drain the VP input FIFOs (they only hold 10 events each) */
static void poll_input(void) {
	uint32_t code, buttons;
	int pressed;
	int32_t x, y;

	while (kbd_poll(&code, &pressed)) key_push(linux_to_quake_key(code), pressed);

	while (ptr_poll(&x, &y, &buttons)) {
		if (ptr_valid) {
			mouse_dx += x - ptr_last_x;
			mouse_dy += y - ptr_last_y;
		}
		ptr_valid = 1;
		ptr_last_x = x;
		ptr_last_y = y;

		/* VNC button mask: bit0 left, bit1 middle, bit2 right, bit3/4 wheel up/down */
		static const int qbutton[5] = {K_MOUSE1, K_MOUSE3, K_MOUSE2, K_MWHEELUP, K_MWHEELDOWN};
		uint32_t changed = buttons ^ ptr_last_buttons;
		for (int b = 0; b < 5; b++)
			if (changed & (1u << b)) key_push(qbutton[b], (buttons >> b) & 1);
		ptr_last_buttons = buttons;
	}
}

void QG_Init(void) {
	input_init();
	fb_fill(RGB565(0, 0, 0));
}

int QG_GetKey(int *down, int *key) {
	poll_input();
	if (keybuf_len == 0) return 0;
	*key = keybuf_key[keybuf_head];
	*down = keybuf_down[keybuf_head];
	keybuf_head = (keybuf_head + 1) % KEYBUF;
	keybuf_len--;
	return 1;
}

void QG_GetMouseMove(int *x, int *y) {
	poll_input();
	*x = mouse_dx;
	*y = mouse_dy;
	mouse_dx = mouse_dy = 0;
}

void QG_GetJoyAxes(float *axes) { memset(axes, 0, sizeof(float) * QUAKEGENERIC_JOY_MAX_AXES); }

void QG_Quit(void) {}

/* ------------------------------------------------------------------- main */

#define HUNK_MB_DEFAULT 32
#define MAX_ARGS 32

/* optional command line from the image, e.g. "-mem 32 +timedemo demo1" */
static int load_args(char **argv, int max) {
	static char buf[1024];
	int argc = 0;
	argv[argc++] = "quake";

	FILE *f = fopen("quake.args", "r");
	if (!f) return argc;
	size_t n = fread(buf, 1, sizeof(buf) - 1, f);
	fclose(f);
	buf[n] = 0;

	char *p = buf;
	while (*p && argc < max) {
		while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') *p++ = 0;
		if (!*p) break;
		argv[argc++] = p;
		while (*p && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') p++;
	}
	return argc;
}

int main(void) {
	static char *argv[MAX_ARGS];
	static quakeparms_t parms;

	uart_init();
	printf("\nQuake on bare-metal RISC-V VP++ (RV%d)\n", __riscv_xlen);

	int nfiles = mramfs_init();
	if (nfiles < 0) {
		printf("ERROR: no game data image in MRAM (use --mram-root-image)\n");
		return 1;
	}
	printf("MRAM image: %d files\n", nfiles);

	int argc = load_args(argv, MAX_ARGS);
	printf("args:");
	for (int i = 1; i < argc; i++) printf(" %s", argv[i]);
	printf("\n");

	COM_InitArgv(argc, argv);
	parms.argc = com_argc;
	parms.argv = com_argv;
	parms.basedir = ".";
	parms.memsize = HUNK_MB_DEFAULT * 1024 * 1024;
	int i = COM_CheckParm("-mem");
	if (i && i + 1 < com_argc) parms.memsize = (int)(Q_atof(com_argv[i + 1]) * 1024 * 1024);
	parms.membase = malloc(parms.memsize);
	if (!parms.membase) {
		printf("ERROR: cannot allocate %d bytes for the hunk\n", parms.memsize);
		return 1;
	}

	i = COM_CheckParm("-qgstats");
	if (i && i + 1 < com_argc) stats_interval = Q_atoi(com_argv[i + 1]);
	exit_after_timedemo = COM_CheckParm("-qgexit") != 0;
	exit_at_timedemo_start = COM_CheckParm("-qgexitstart") != 0;
	use_blitter = COM_CheckParm("-qgblit") != 0;
	extern int qg_vid_pages;
	qg_vid_pages = use_blitter ? 2 : 1; /* the blitter copies one page while Quake draws the other */
	i = COM_CheckParm("-qgres");
	if (i && i + 1 < com_argc) {
		int w = 0, h = 0;
		if (sscanf(com_argv[i + 1], "%dx%d", &w, &h) == 2 && w >= 320 && h >= 200 && w <= FB_WIDTH &&
		    h <= FB_HEIGHT && w % 8 == 0) {
			qg_res_width = w;
			qg_res_height = h;
		} else {
			printf("-qgres %s ignored: need WxH with 320 <= W <= %d (multiple of 8), 200 <= H <= %d\n",
			       com_argv[i + 1], FB_WIDTH, FB_HEIGHT);
		}
	}
	video_setup();
	if (COM_CheckParm("-qgspan") || COM_CheckParm("-qgsurf")) {
		qg_span_unit = 1;
		qg_surf_unit = COM_CheckParm("-qgsurf") != 0;
		D_SpanUnitInit();
	}
	printf("video: %dx%d, scale %d\n", SRC_W, SRC_H, SCALE);
	frame_hash_enabled = COM_CheckParm("-qgcrc") != 0;
	extern int qg_fixed_clock;
	extern double qg_fixed_time;
	qg_fixed_clock = frame_hash_enabled;
	printf("blit: %s\n", use_blitter ? "palette blitter (DMA)" : "CPU");

	uint64_t t0 = time_us();
	Host_Init(&parms);
	printf("Host_Init done (%llu ms simulated)\n", (unsigned long long)((time_us() - t0) / 1000));

	stats_t0 = time_us();
	stats_i0 = read_instret();
	stats_c0 = read_cycle();

	double oldtime = Sys_FloatTime() - 0.1;
	for (;;) {
		if (qg_fixed_clock) qg_fixed_time += 0.02; /* -qgcrc: 50 Hz simulated frames */
		double newtime = Sys_FloatTime();
		QG_Tick(newtime - oldtime);
		oldtime = newtime;
	}
}
