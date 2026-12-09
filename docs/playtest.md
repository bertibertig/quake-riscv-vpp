# Playtest checklist

What to check when playing the port via VNC. Every new feature, bug fix or changed control
gets an entry right away (short, checkable, with the commit hash or "`c11be81`").
Entries up to `19c011b` were added later from the Git history and [milestones.md](milestones.md).

Start: `scripts/playtest.sh` (starts the VP and opens the VNC viewer; `--full`, `--map`, `--res`,
`--preset plain|accel|fast`, see `--help`). By hand: `make run-quake QUANTUM=100000` (shareware) or
`make run-quake GAME=full QUANTUM=100000`, then `vncviewer localhost:5900`. Exit the VP with `Ctrl-a`, `Ctrl-x`.

## Start-up and data

- [ ] `make run-quake` builds the image and starts: the UART shows "Quake on bare-metal RISC-V VP++", "Playing shareware version." and `Host_Init done` — `4679c35`
- [ ] Without a separate shareware directory, the full version's identical `PAK0.PAK` is used automatically — `c11be81`
- [ ] Full version: `make run-quake GAME=full` shows "Playing registered version"; `QUAKE_ARGS='+map e2m1'` loads E2M1 (only in `pak1.pak`) — `4679c35`
- [ ] `QUAKE_ARGS` reaches the engine (UART line `args: ...`) — `4679c35`
- [ ] No `TRAP` lines on the UART during start-up (misaligned accesses are emulated silently) — `4679c35`

## Graphics

- [ ] The picture is 640×480 (2× scaled), centred with black bars on the 800×480 framebuffer, colours correct (palette) — `4679c35`
- [ ] `demo1` runs as the attract loop after start-up and looks correct (no stripes, no wrong colours) — `4679c35`
- [ ] Palette changes work: damage flash (red), item pickup (yellow), underwater tint — `4679c35`
- [ ] Console (`~` or the menu entry) and the menu are readable — `4679c35`

## Input

- [ ] Esc opens the main menu; arrow keys and Enter navigate it — `4679c35`
- [ ] Enter, Enter in the main menu starts a new game on `start` — `4679c35`
- [ ] Arrow keys move and turn, Ctrl fires, Space jumps, Shift runs — `4679c35`
- [ ] Mouse: moving the VNC pointer turns the view (relative motion), left button fires, wheel changes weapons — `4679c35`
- [ ] F1–F12 and number keys 1–8 (weapon selection) work — `4679c35`
- [ ] Keys do not get stuck after releasing them — `4679c35`

## Timing and benchmarks

- [ ] Game speed in play feels like real time (`Sys_FloatTime` = host wall-clock via `rdtime`) — `19c011b`
- [ ] `QUANTUM=100000` is noticeably smoother than the default (about 5×) — `19c011b`
- [ ] `scripts/timedemo.py --quantum 100000` prints sim FPS ≈ 10.1 for `demo1` (wall FPS depends on the host: ≈ 17–18 on the 8-thread host, ≈ 32 on the 32-thread host) — `19c011b`
- [ ] `-qgexit` powers off after the timedemo, `-qgexitstart` when the timed interval starts — `19c011b`

## Acceleration (Phase 6)

- [ ] `QUAKE_ARGS='-qgblit'` (patched VP): the UART shows `blit: palette blitter (DMA)`; the picture is identical to the CPU blit (position, colours, 2× scaling, no stripes or missing lines) — `c11be81`
- [ ] `-qgblit`: palette changes (damage flash, pickups, underwater) also appear with the blitter — `c11be81`
- [ ] `-qgblit` makes the game visibly smoother via VNC than without — `c11be81`
- [ ] `make run-mathtest` prints `mathtest: ... 0 mismatches: PASS` — `c11be81`
- [ ] With `fastmath.c` (default build) nothing looks different: walls, edges and models in the right places, no gaps between polygons — `c11be81`

## Performance and resolutions (Phase 8)

Start with `make run-quake QUANTUM=100000 QUAKE_ARGS='...'` (needs the patched VP: `make vp`).

- [ ] `-qgblit -qgsurf`: UART shows `span unit: ring of 128 descriptors`; walls, floors and textures look exactly as without it (no stripes, no wrong or flickering textures, no holes) — `3a2bda6`
- [ ] `-qgblit -qgsurf`: water, slime and lava wobble as usual (turbulent textures on the span unit) — `3a2bda6`
- [ ] `-qgblit -qgsurf`: monsters and weapon are drawn correctly in front of/behind walls (z buffer from the span unit) — `3a2bda6`
- [ ] `-qgblit -qgsurf`: dynamic lights (rocket, muzzle flash) and flickering lights light the walls; two identical ammo boxes next to each other both look right — `3a2bda6`
- [ ] `-qgblit -qgsurf`: noticeably smoother than `-qgblit` alone (about 100 vs. 60 FPS in `timedemo demo1`) — `3a2bda6`
- [ ] `-qgblit`: status bar, console and menu are drawn correctly with the two frame buffers (no flicker between old and new values, e.g. ammo count after firing) — `3a2bda6`
- [ ] `-qgres 400x240`: picture fills the whole 800×480 VNC screen, HUD and console readable — `3a2bda6`
- [ ] `-qgres 640x480` and `-qgres 800x480`: sharp 1:1 picture, centred (640×480) or full screen (800×480), menus and console usable — `3a2bda6`
- [ ] Underwater at all resolutions (e.g. jump into water on E1M1): the wavy underwater view works, no crash — `3a2bda6`
- [ ] Invalid `-qgres 123x45` is ignored with a message on the UART, the game starts at 320×240 — `3a2bda6`
- [ ] `scripts/timedemo.py --hash` gives the same hash with and without `-qgsurf` (`34cd7cc1` for 320×240) — `3a2bda6`

## Tools

- [ ] `scripts/playtest.sh` starts the shareware with `-qgblit -qgsurf -qgres 400x240` and opens the VNC viewer by itself; after `Ctrl-a`, `Ctrl-x` the viewer closes too — not committed yet
- [ ] `scripts/playtest.sh --full --map e2m1 --res 640x480` starts the full version directly in E2M1 at 640×480 — not committed yet
- [ ] `scripts/playtest.sh` refuses to start while another VP is listening on port 5900; `--port 5901` runs a second VP next to it — not committed yet

- [ ] `scripts/profile-run.sh` prints a hotspot table; total simulated time ≈ the M6 value (95.7 s for `demo1` at 10 ns quantum) — `b36a6da`
- [ ] `scripts/vnc-record.py` records a WebM; with and without a running recording the wall-clock FPS of a timedemo is the same within measurement noise — `317c125`
