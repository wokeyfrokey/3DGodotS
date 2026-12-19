# 3DGodotS Roadmap

Development milestones for getting Godot 4.3 rendering on Nintendo 3DS hardware.

## Phase 0 — Baseline ✅

Goal: prove the toolchain and stock port build/launch pipeline.

- [x] Confirm toolchain: `3dsxtool` and `picasso` reachable in `PATH`, `DEVKITPRO` set
- [x] Compile the unmodified port to a `.3dsx` (devkitARM r68 / GCC 16.1, clean build in ~20 min)
- [x] Boot headlessly in the Azahar emulator (GDScript runs, no rendering) — verified 2026-12-19: `Hello from gdscript on Godot 4.3-rc (custom_build)` prints on the libctru debug console, no crashes

## Phase 1 — Minimal 2D Output

Goal: get the first pixels on screen from GDScript.

- [x] Wire a thin `citro2d` canvas hook implementing `RendererCanvasRender` — Step A (smoke quad, commit `9c0749a5a1`) + Step B (real scene data via test `Game.pck`) verified 2026-12-19: RGB ColorRect strips and a 48×40 `Sprite2D`/`ImageTexture` render pixel-exact on `GFX_TOP` (Morton swizzle, `GPU_RGBA8` byte order, pow2 padding + v-inverted UVs all settled)
- [ ] Draw a single GDScript-controlled textured quad on `GFX_TOP` (400×240) — runtime-texture path proven with the test game; remaining: `StreamTexture`/PNG assets from the PCK and tiled/`AtlasTexture` source-rect draws
- [ ] Canvas transforms: rotation/skew fidelity, clipping, z-order/sorting correctness
- [ ] Font rendering path (`RasterizerMemory` glyph atlas → citro2d draws)

## Phase 2 — Dual-Screen & Input

Goal: the full 3DS screen/input surface exposed to Godot.

- [ ] Route both screens: `GFX_TOP` (400×240) and `GFX_BOTTOM` (320×240)
- [ ] Map Circle Pad, C-Stick, face/shoulder buttons, and the touchscreen
- [ ] Expose a custom `N3DS` GDScript singleton for hardware internals:
      battery level, free RAM, 3D slider, lid/sleep state, gyroscope/accelerometer,
      Wi-Fi/sockets

## Phase 3 — Audio & Tooling

Goal: sound and developer ergonomics within hardware budget.

- [ ] Replace the `Dummy` audio driver with a real `ndsp` implementation
- [ ] Add an on-device debug overlay (RAM usage / FPS)
- [ ] Keep memory lean — the whole engine + game must fit the 128 MB RAM budget
- [ ] Fix known memory-reporting bug: boot console shows `Used -3972mb of ram out of 96mb`
      (signed 32-bit overflow + wrong total; observed in Phase 0 Azahar boot)
