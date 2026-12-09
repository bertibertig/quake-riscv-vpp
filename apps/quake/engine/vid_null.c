/*
Copyright (C) 1996-1997 Id Software, Inc.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/
// vid_null.c -- null video driver to aid porting efforts
//
// [quake-riscv-vpp] Copy of quakegeneric's vid_null.c: the resolution is chosen at run time
// (qg_res_width/qg_res_height, set by apps/quake/qg_vp.c from "-qgres WxH"), the frame and z buffers
// are allocated in VID_Init, and the underwater warp is limited to WARP_WIDTH x WARP_HEIGHT like
// WinQuake (the original allowed 320x240, but r_main.c's warp buffer has only 320x200 bytes).
// With qg_vid_pages = 2 (set with -qgblit) there are two frame buffers: the palette blitter copies one
// while Quake draws the next frame into the other (vid.numpages makes Quake redraw the status bar etc.
// on both pages).

#include "quakedef.h"
#include "d_local.h"

#include "quakegeneric.h"

viddef_t	vid;				// global video state

int		qg_res_width = 320, qg_res_height = 240;
int		qg_vid_pages = 1;
static byte	*vid_pages[2];
static int	vid_page;

byte	*vid_buffer;
short	*zbuffer;
byte	*surfcache;
size_t	surfcache_size;

void	VID_SetPalette (unsigned char *palette)
{
	// quake generic
	QG_SetPalette(palette);
}

void	VID_ShiftPalette (unsigned char *palette)
{
	// quake generic
	QG_SetPalette(palette);
}

void	VID_Init (unsigned char *palette)
{
	int w = qg_res_width, h = qg_res_height;

	if (qg_vid_pages != 2)
		qg_vid_pages = 1;
	vid_pages[0] = vid_buffer = malloc((size_t)w * h);
	vid_pages[1] = qg_vid_pages == 2 ? malloc((size_t)w * h) : vid_buffer;
	zbuffer = malloc((size_t)w * h * sizeof(short));
	if (!vid_buffer || !vid_pages[1] || !zbuffer)
		Sys_Error ("VID_Init: no memory for %dx%d", w, h);

	vid.width = vid.conwidth = w;
	vid.height = vid.conheight = h;
	vid.maxwarpwidth = w < WARP_WIDTH ? w : WARP_WIDTH;
	vid.maxwarpheight = h < WARP_HEIGHT ? h : WARP_HEIGHT;
	vid.aspect = 1.0;
	vid.numpages = qg_vid_pages;
	vid.colormap = host_colormap;
	vid.fullbright = 256 - LittleLong (*((int *)vid.colormap + 2048));
	vid.buffer = vid.conbuffer = vid_buffer;
	vid.rowbytes = vid.conrowbytes = w;
	
	d_pzbuffer = zbuffer;

	surfcache_size = D_SurfaceCacheForRes(w, h);
	surfcache = malloc(surfcache_size);
	D_InitCaches (surfcache, surfcache_size);

	// quake generic
	QG_Init();
}

void	VID_Shutdown (void)
{
		free(surfcache);
}

void	VID_Update (vrect_t *rects)
{
	// quake generic
	QG_DrawFrame(vid.buffer);

	// [quake-riscv-vpp] draw the next frame into the other page
	if (qg_vid_pages == 2)
	{
		vid_page ^= 1;
		vid.buffer = vid.conbuffer = vid_buffer = vid_pages[vid_page];
	}
}

/*
================
D_BeginDirectRect
================
*/
void D_BeginDirectRect (int x, int y, byte *pbitmap, int width, int height)
{
}


/*
================
D_EndDirectRect
================
*/
void D_EndDirectRect (int x, int y, int width, int height)
{
}


