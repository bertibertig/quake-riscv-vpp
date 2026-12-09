/*
 * Driver for the span unit of the patched VP (patches/riscv-vp-plusplus/0003-*): textured spans and
 * z spans of a surface are drawn by the device ("-qgspan"), optionally it also builds the lit surfaces in
 * the surface cache ("-qgsurf"). Hooks in apps/quake/engine/d_edge.c, d_surf.c and r_surf.c.
 *
 * Copyright (C) 2026 the project authors. GPL-2.0-or-later (like the Quake source).
 */
#ifndef QG_SPANUNIT_H
#define QG_SPANUNIT_H

struct espan_s;

extern int qg_span_unit;           /* set by "-qgspan" (or "-qgsurf") */
extern int qg_surf_unit;           /* set by "-qgsurf": the unit also builds the surface cache */
extern unsigned qg_span_unit_head; /* descriptors submitted */
extern unsigned qg_span_unit_done; /* descriptors known to be finished */

void D_SpanUnitInit(void);
/* queue the current surface (cacheblock, cachewidth, D_CalcGradients state) for drawing */
void D_SpanUnitSubmit(struct espan_s *spans);
/* the same for a turbulent surface (water, slime, lava: Turbulent8) */
void D_SpanUnitSubmitTurb(struct espan_s *spans);
void D_SpanUnitWait(void);
/* surface cache building (-qgsurf): R_DrawSurface builds the lightmap into the slot returned by
 * D_SurfaceUnitLightSlot (it belongs to the next descriptor), then calls D_SurfaceUnitSubmit */
unsigned *D_SurfaceUnitLightSlot(void);
void D_SurfaceUnitSubmit(int mip, const unsigned char *source, int texwidth, int tmax, int soffset,
                         const unsigned char *basetptr, unsigned char *dest, int rowbytes, int numhblocks,
                         int numvblocks, int lightwidth);

/* wait until the unit has finished everything queued (cheap if nothing is pending) */
static inline void D_SpanUnitSync(void) {
	if (qg_span_unit_head != qg_span_unit_done) D_SpanUnitWait();
}

#endif
