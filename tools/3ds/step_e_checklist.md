# Phase 1 — Step E checklist: transforms / clipping / z-order

Scope: `platform/3ds/servers/rendering/rasterizer_3ds.h` + `tools/3ds/test_game/`.
Verify per standing rules: build via `tools\3ds\build.bat`, run Azahar, text-only
pixel scans + console OCR, same-frame calibration (use `tools/3ds/verify_scan.py`).

## 0. Current-state facts (established 2026-12-19, source-verified)

- Godot 4.3 has **no TYPE_SCISSOR commands** in the item list. Clipping is computed
  at CULL time on the CPU: `RendererCanvasCull::_cull_canvas_item` intersects the
  ancestor chain into `Item::final_clip_rect` (canvas space) and sets
  `final_clip_owner` to the clipping ancestor (`renderer_canvas_cull.cpp:312-314`).
  RD consumes it at draw time via `current_clip->final_clip_rect`
  (`renderer_canvas_render_rd.cpp:991,1203`). Items fully outside a clip are
  already dropped at attach (`p_clip_rect.intersects(p_global_rect)`).
- `C3D_SetScissor(GPU_SCISSORMODE mode, u32 left, u32 top, u32 right, u32 bottom)`
  — corner rect, NOT x/y/w/h (installed header `c3d/base.h:21`). citro2d 1.7.0
  exposes **no** scissor wrapper; state change through raw C3D requires
  `C2D_Flush()` first (vertex batching, public API `C2D_Flush` in `c2d/base.h:219`).
- Z-sorting is done by shared cull (`z_list` builder in
  `_render_canvas_item_tree`); our `canvas_render_items` walks `p_item_list`
  in order, so painter's order should already be correct — needs hardware proof.
- `_draw_textured_rect` decomposes xf as `scale = basis.length()` (always ≥ 0) +
  `atan2` rotation: **negative-determinant (mirrored) bases lose their flip**.
  Sprite2D.`flip_h/flip_v` is safe (reaches us as CANVAS_RECT_FLIP_* via
  canvas_item.cpp / cull normalization — proven in Step D), but
  `scale = Vector2(-1, 1)` on the node's Transform is NOT.
- Rotation anchor: textured path anchors rotation on the UNROTATED quad center
  ("good enough" comment). Matches Sprite2D (centered, pivot=texture center) but
  NOT ColorRect semantics (default pivot = top-left `offset` corner).
- Skew/shear: `C2D_DrawImage` cannot express a general affine (pos/size/angle
  only). Untextured quads are fine (`_draw_quad` xforms 4 corners).

## 1. Rasterizer implementation tasks (order = do-first)

- [x] **E-0 spike (settle conventions before coding):** DONE. (a) Scissor law:
  `C3D_SetScissor(GPU_SCISSOR_NORMAL, p1,p2,p3,p4)` → visible x∈[400−p4,400−p2],
  y∈[240−p3,240−p1]; to clip a game rect [L,R]×[T,B] pass (240−B, 400−R, 240−T,
  400−L); half-open [L,R)×[T,B), pixel-exact. (b) `final_clip_owner` arrives
  pre-intersected (no clip stack needed). (c) det<0 confirmed for `scale.x=-1`.
  (d) CanvasLayer canvases DO reach `canvas_render_items` per-call with their own
  transform; ordering works via viewport call order.
- [x] **E-1 scissor per item:** DONE (commit `eb6bb3ac6d`). Member `current_clip` +
  `_apply_clip()` (flush only on change, clamp to 400×240, degenerate→disable);
  `_render_item` uses `p_canvas_transform.xform(owner->final_clip_rect)`, early
  returns on <1px clips. Pass-end restore.
- [x] **E-2 `TYPE_CLIP_IGNORE`:** DONE. `CommandClipIgnore` handled in
  `_render_item`: when `ci->ignore`, `_apply_clip(Rect2())` drops the scissor for
  the item's remaining commands. Verified via magenta bleed probe (§2 C-series).
- [x] **E-3 mirror-preserving decomposition:** DONE (commit `3c4833b916`).
  Axis-aligned det<0 bases intercept before polar decomposition; mirror carried
  as citro2d-native negative draw scale (AABB-centered). Pixel parity with
  FLIP_H/FLIP_V proven. Rotation/shear+mirror falls through (open E-4/E-5).
- [ ] **E-4 rotation anchor for textured rects:** Sprite2D centered=true is the
  tested case (pivot at quad center — current compensation correct). For
  ColorRect-style top-left pivots the textured path is only reached via
  `draw_texture_rect` from `_draw()`: verify anchor vs RD mathematically, fix the
  pos-compensation formula if the test shows drift at 90/180/270 deg.
  OPEN — needs §2 T1..T4 rotation probes.
- [ ] **E-5 skew decision (documented limitation):** textured + skewed basis draws
  with rotation + axis scales only (shear dropped). Record in code comment +
  ROADMAP; revisit when a custom-vertex path replaces C2D_DrawImage.
  OPEN — add explicit comment at the decomposition + ROADMAP note.
- [x] **E-6 CanvasLayer:** RESOLVED — layers DO reach `canvas_render_items` as
  separate calls with their own transform; no extra wiring needed. Proven by §2
  Z5 (layer=1 above main, layer=-1 below main, negative layer still shows).

## 2. Test scene matrix (add to `tools/3ds/test_game/`, new `StepE` subtree)

Layout rule: keep every target on a distinct background color band, ≥ 8px gaps,
all assertions expressed in GAME px so `verify_scan.py` can check them.
Repack with `tools\3ds\pack_test_pck.py` after edits; `rg`-verify edits landed
(edit tool silently dropped writes once before).

Transforms (each target = 1 node, marker ctex or AtlasTexture):
- [ ] T1: Sprite2D rotation 30°, position (60,60), expect quad corners at
  xformed positions (compare `xf.xform` math, ±2px).
- [ ] T2: Sprite2D non-uniform scale (2, 0.5) rotated -45°.
- [ ] T3: Parent Node2D rotate 20° + scale 1.5 → child Sprite2D at local offset:
  proves inheritance reaches the rasterizer `final_transform`.
- [ ] T4: ColorRect rotated 45° (pivot top-left) via `_draw()`-free
  `Control.rotation` — exercises `_draw_quad` corner path.
- [x] T5: Sprite2D `flip_h=true` (flag path) vs T6: Sprite2D
  `scale = Vector2(-1, 1)` (E-3 basis-mirror path) — both must render identically
  mirrored content at the same footprint. DONE: P1(scale.x=-1)==P2(flip_h) at
  x118..142, P3(scale.y=-1)==P4(flip_v) at x158..182; asymmetric content crop
  proves mirror DIRECTION not just position.
- [ ] T7: AtlasTexture crop under rotation (crop xform = full affine, reuses
  Step D region math — regression guard).
- [ ] T8 (documented fail, not blocking): skewed `draw_set_transform` textured
  rect — visually note shear loss; untextured skewed ColorRect must shear fully.

Clipping:
- [x] C1: `clip_children=true` Node2D (100x80 rect at (60,150)) with a child
  ColorRect extending beyond all 4 edges → scan: colors bleed 0px outside. DONE
  (step_e1: cyan clipper x150..239 y140..189, no bleed on any edge).
- [x] C2: nested clips (outer 100x80, inner child clip 60x60) → effective =
  intersection; scan corners + edges individually. DONE (orange inner clipper:
  visible only at intersection, per-edge bleed checks pass).
- [x] C3: `Control.clip_contents=true` (Panel-like) with oversized child. DONE
  (inner clip target uses Control.clip_contents).
- [ ] C4: rotated parent clip (45°) → verify bbox approximation: corners of the
  child show the AABB (proves no crash/garbage; record as expected-approx). OPEN.
- [ ] C5: clip edge exactly ON a texture boundary → off-by-one scan on
  left/top/right/bottom (proves the inclusive/exclusive edge semantics learned
  in E-0(a)). OPEN.
- [x] C6: scissor vs batching: draw item A (unclipped) → item B (clipped) →
  item A-again overlapping B's clip zone → A's later pixels must NOT be cut by
  B's scissor. DONE (magenta rect drawn after clipped items keeps its band;
  flush-on-change placement proven correct).
- [x] C7: `clip_children=false` sibling overlapping C1's zone → must bleed
  freely (guard against scissor leaking after restore). DONE (no leak: lime
  status bar + later unclipped draws render normally past the clipper).

Z-order / sorting:
- [x] Z1: three 20x20 ColorRects same footprint, tree order → top is last. DONE
  (step_e2 Z1 orange top).
- [x] Z2: `z_index` overrides tree order (z=1 above, z=-1 below despite order).
  DONE.
- [x] Z3: `z_as_relative=true` parent-chain flattening. DONE (z3 parent z=5 chain
  beats later z=0 sibling).
- [x] Z4: textured quad vs ColorRect mixed z (no reorder between paths). DONE
  (lime Sprite2D z=1 above yellow z=0 rect).
- [x] Z5: CanvasLayer layer=1 above main canvas, layer=-1 below main but still
  visible. DONE (E-6 resolved; white layer-1 patch over SpriteCtex, yellow
  layer=-1 patch at x264..).
- [ ] Z6: `y_sort_enabled=true` parent with sprites at different y. OPEN.
- [x] Z7: `modulate` chain multiply (0.5 gray parent × white child → dim gray).
  DONE (step_e2 Z7 ~127).

Status: status bar must stay LIME (churn alive) — if it turns MAGENTA the script
died mid-frame, discard the capture (see verify_scan.py guard).

## 3. Verification pass (bake the calibration guard in)

- [ ] Use `tools/3ds/verify_scan.py <capture.png>` — it auto-derives ox/oy/sx/sy
  from SAME-FRAME landmarks (status bar top = game y230, first all-black chrome
  row below the bar = game y240; red column start = x0, blue column end = x400)
  and REFUSES to scan if landmarks are ambiguous, instead of silently mis-mapping.
  It also reports status-bar color semantics (lime=churning, white=stepC,
  magenta=DEAD SCRIPT, orange=churn load failed).
- [ ] For every target: scan 3+ rows through the feature, assert class-run
  spans against expected game-px footprints (±2px), and assert the OUTSIDE
  pixels equal the background (bleed check is per-edge, not per-corner only).
- [ ] Console: OCR via existing `ocr4.py`; no new persistent printfs in the
  committed state — E-0 traces must be removed or capped+guarded like the
  eviction proof (cap 10, boot-only).

## 4. Done criteria

1. E-1..E-4 + E-6 pass all applicable §2 scans; E-0 conventions written into
   code comments; E-5 limitation documented in `rasterizer_3ds.h` + ROADMAP.
2. Scissor restore verified leak-free (C7) and flush-correct (C6).
3. Regression: Step B/C/D targets re-scanned green in the same capture
   (4 atlas crops, 2 flip strips, churn eviction stable).
4. All E-0 scaffolding stripped; single commit `3ds: Step E - ...` pushed to
   `origin/3ds`; ROADMAP line 19 checked; Engram updated (scissor origin
   semantics, mirror-det fix, layer-canvas behavior = durable contracts).
