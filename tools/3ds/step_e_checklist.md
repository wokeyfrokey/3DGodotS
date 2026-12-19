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

- [ ] **E-0 spike (settle conventions before coding):** one throwaway build that
  (a) scissors a known rect and pixel-scans which edges survive → determines
  `C3D_SetScissor` origin/Y direction in the citro3d top-screen framebuffer
  (assume top-left, y-down — PROVE it; `left/top/right/bottom` naming suggests
  inclusive/exclusive edges — record exact semantics), (b) logs whether any item
  reaches `canvas_render_items` with a non-null `final_clip_owner` (bounded
  printf, remove after), (c) logs `det(basis) < 0` occurrences for the mirror
  test node, (d) confirms CanvasLayer canvases reach `canvas_render_items`
  (print `p_to_render_target` / item counts per canvas).
- [ ] **E-1 scissor per item:** in `_render_item`, derive `xf_clip`:
  owner = `p_item->final_clip_owner` (skip when `clip_ignore` was ever set — see
  E-2). Transform the owner's `final_clip_rect` by `p_canvas_transform` (canvas
  space → screen px), round outward, clamp to [0,399]x[0,239]; if empty → draw
  nothing. `C2D_Flush(); C3D_SetScissor(GPU_SCISSOR_NORMAL, l,t,r,b);` before
  commands, `C2D_Flush(); C3D_SetScissor(GPU_SCISSOR_DISABLE, 0,0,0,0);` after.
  Nested clips need NOTHING extra (already intersected at cull). Rotated clips
  approximate by bbox of the 4 transformed corners (PICA scissor is axis-aligned;
  document as a hard platform limit).
- [ ] **E-2 `TYPE_CLIP_IGNORE`:** command exists (`CommandClipIgnore`) — cull
  marks items using `draw_with_custom_clip`/`clip_children_mode`. Phase 1: honor
  by treating `final_clip_owner == nullptr` during that item's draws only.
  Verify the command type actually appears in lists before adding handling.
- [ ] **E-3 mirror-preserving decomposition** in `_draw_textured_rect`:
  `det = bx.x*by.y - bx.y*by.x; if (det < 0) scale_y = -scale_y;` (flip ONE axis,
  after the compensating-scale computation, matching how Godot RD draws negative
  bases). Keep FLIP_* flags handling as-is (Step D, commit `921f244a45`).
- [ ] **E-4 rotation anchor for textured rects:** Sprite2D centered=true is the
  tested case (pivot at quad center — current compensation correct). For
  ColorRect-style top-left pivots the textured path is only reached via
  `draw_texture_rect` from `_draw()`: verify anchor vs RD mathematically, fix the
  pos-compensation formula if the test shows drift at 90/180/270 deg.
- [ ] **E-5 skew decision (documented limitation):** textured + skewed basis draws
  with rotation + axis scales only (shear dropped). Record in code comment +
  ROADMAP; revisit when a custom-vertex path replaces C2D_DrawImage.
- [ ] **E-6 CanvasLayer:** if E-0(d) shows layers never reach us, wire
  `RendererViewport`'s canvas loop (dummy path may only render the canvas whose
  RID equals the viewport canvas — check `canvas_set_parent`/attach in dummy
  canvas storage). Expect: layer canvases arrive as separate
  `canvas_render_items` calls with their own transform; painter order = viewport
  layer sort (negative below main).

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
- [ ] T5: Sprite2D `flip_h=true` (flag path) vs T6: Sprite2D
  `scale = Vector2(-1, 1)` (E-3 basis-mirror path) — both must render identically
  mirrored content at the same footprint.
- [ ] T7: AtlasTexture crop under rotation (crop xform = full affine, reuses
  Step D region math — regression guard).
- [ ] T8 (documented fail, not blocking): skewed `draw_set_transform` textured
  rect — visually note shear loss; untextured skewed ColorRect must shear fully.

Clipping:
- [ ] C1: `clip_children=true` Node2D (100x80 rect at (60,150)) with a child
  ColorRect extending beyond all 4 edges → scan: colors bleed 0px outside.
- [ ] C2: nested clips (outer 100x80, inner child clip 60x60) → effective =
  intersection; scan corners + edges individually (each edge separately proves
  the intersect, not just a centered box).
- [ ] C3: `Control.clip_contents=true` (Panel-like) with oversized child.
- [ ] C4: rotated parent clip (45°) → verify bbox approximation: corners of the
  child show the AABB (proves no crash/garbage; record as expected-approx).
- [ ] C5: clip edge exactly ON a texture boundary → off-by-one scan on
  left/top/right/bottom (proves the inclusive/exclusive edge semantics learned
  in E-0(a)).
- [ ] C6: scissor vs batching: draw item A (unclipped) → item B (clipped) →
  item A-again overlapping B's clip zone → A's later pixels must NOT be cut by
  B's scissor (proves `C2D_Flush` placement; without flush, citro2d batches A+B
  under one scissor and A bleeds — the decisive flush test).
- [ ] C7: `clip_children=false` sibling overlapping C1's zone → must bleed
  freely (guard against scissor leaking after restore).

Z-order / sorting:
- [ ] Z1: three 20x20 ColorRects same footprint, tree order R,G,B → top pixel B.
- [ ] Z2: same three, middle one `z_index=1` → top = that one; add a later-tree
  node with `z_index=-1` → it goes BELOW despite tree order.
- [ ] Z3: `z_as_relative=true` chain: parent z=5 children z=1 → children render
  above z=0 siblings but relative to parent (cull flattens — verify).
- [ ] Z4: textured quad vs ColorRect overlap with mixed z → proves we never
  reorder between textured/untextured paths.
- [ ] Z5: CanvasLayer layer=1 ColorRect → above everything main-canvas;
  layer=-1 → below main canvas; negative layer must still show.
- [ ] Z6: `y_sort_enabled=true` parent with 3 sprites at different y → overlap
  order follows y (proves cull's y-sort reaches our list order).
- [ ] Z7: modulate check while at it: `self_modulate`/`modulate` chain multiply
  (0.5,0.5,0.5) parent × white child → child dims to half (TintMult already
  verified for textures; add untextured rect case).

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
