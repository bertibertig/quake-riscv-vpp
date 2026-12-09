/*
 * Driver for the span unit of the patched VP (see spanunit.h and
 * third_party/riscv-vp-plusplus/vp/src/platform/common/span_unit.h for the register map).
 *
 * Copyright (C) 2026 the project authors. GPL-2.0-or-later (like the Quake source).
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "quakedef.h"
#include "r_local.h"
#include "d_local.h"
#include "spanunit.h"

#define SU_BASE 0x13001000u
#define SU_REG(off) (*(volatile uint32_t *)(SU_BASE + (off)))
#define SU_RING_BASE SU_REG(0x000)
#define SU_RING_SIZE SU_REG(0x004)
#define SU_HEAD SU_REG(0x008)
#define SU_TAIL SU_REG(0x00C)
#define SU_STATUS SU_REG(0x010)

#define RING 128 /* descriptors (power of two) */
#define DESC_WORDS 32

int qg_span_unit, qg_surf_unit;
unsigned qg_span_unit_head, qg_span_unit_done;
static uint32_t ring[RING][DESC_WORDS] __attribute__((aligned(128)));
/* lightmaps of queued surface descriptors (same index as the descriptor) */
static unsigned light_ring[RING][18 * 18];

void D_SpanUnitInit(void) {
	SU_RING_BASE = (uint32_t)(uintptr_t)ring;
	SU_RING_SIZE = RING;
	qg_span_unit_head = qg_span_unit_done = 0;
	printf("span unit: ring of %d descriptors at %p\n", RING, (void *)ring);
}

static inline uint32_t fbits(float f) {
	uint32_t u;
	memcpy(&u, &f, 4);
	return u;
}

void D_SpanUnitWait(void) {
	unsigned head = qg_span_unit_head;
	unsigned tail;
	while ((tail = SU_TAIL) != head) {
	}
	qg_span_unit_done = tail;
	if (SU_STATUS & 2) Sys_Error("span unit: memory access outside RAM");
}

/* wait until the descriptor slot "head" is free */
static inline void wait_slot(unsigned head) {
	if (head - qg_span_unit_done >= RING) {
		while (head - (qg_span_unit_done = SU_TAIL) >= RING) {
		}
	}
}

unsigned *D_SurfaceUnitLightSlot(void) {
	wait_slot(qg_span_unit_head);
	return light_ring[qg_span_unit_head & (RING - 1)];
}

void D_SurfaceUnitSubmit(int mip, const unsigned char *source, int texwidth, int tmax, int soffset,
                         const unsigned char *basetptr, unsigned char *dest, int rowbytes, int numhblocks,
                         int numvblocks, int lightwidth) {
	unsigned head = qg_span_unit_head;
	wait_slot(head);
	uint32_t *d = ring[head & (RING - 1)];
	d[0] = 4; /* surface */
	d[1] = mip;
	d[2] = (uint32_t)(uintptr_t)source;
	d[3] = texwidth;
	d[4] = tmax;
	d[5] = soffset;
	d[6] = (uint32_t)(uintptr_t)basetptr;
	d[7] = (uint32_t)(uintptr_t)dest;
	d[8] = rowbytes;
	d[9] = numhblocks;
	d[10] = numvblocks;
	d[11] = lightwidth;
	d[12] = (uint32_t)(uintptr_t)light_ring[head & (RING - 1)];
	d[13] = (uint32_t)(uintptr_t)vid.colormap;
	qg_span_unit_head = ++head;
	SU_HEAD = head;
}

static void submit_spans(espan_t *spans, uint32_t flags, const int *turb) {
	unsigned head = qg_span_unit_head;
	wait_slot(head);
	uint32_t *d = ring[head & (RING - 1)];
	d[0] = flags;
	d[1] = (uint32_t)(uintptr_t)cacheblock;
	d[2] = cachewidth;
	d[3] = (uint32_t)(uintptr_t)spans;
	d[4] = (uint32_t)(uintptr_t)d_viewbuffer;
	d[5] = screenwidth;
	d[6] = (uint32_t)(uintptr_t)d_pzbuffer;
	d[7] = d_zwidth;
	d[8] = sadjust;
	d[9] = tadjust;
	d[10] = bbextents;
	d[11] = bbextentt;
	d[12] = fbits(d_sdivzorigin);
	d[13] = fbits(d_sdivzstepu);
	d[14] = fbits(d_sdivzstepv);
	d[15] = fbits(d_tdivzorigin);
	d[16] = fbits(d_tdivzstepu);
	d[17] = fbits(d_tdivzstepv);
	d[18] = fbits(d_ziorigin);
	d[19] = fbits(d_zistepu);
	d[20] = fbits(d_zistepv);
	d[21] = (uint32_t)(uintptr_t)turb;
	qg_span_unit_head = ++head;
	SU_HEAD = head;
}

void D_SpanUnitSubmit(espan_t *spans) { submit_spans(spans, 3, NULL); /* texture + z */ }

void D_SpanUnitSubmitTurb(espan_t *spans) {
	/* turbulent texture + z, turbulence table as in Turbulent8 */
	submit_spans(spans, 8 | 2, sintable + ((int)(cl.time * SPEED) & (CYCLE - 1)));
}
