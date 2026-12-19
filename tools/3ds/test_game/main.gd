extends Node2D
# 3DGodotS Phase 1 Steps B+C: proves real scene data flows through
# RasterizerCanvas3DS::canvas_render_items (RGB strips) and settles the
# runtime texture upload path (PICA Morton swizzle, GPU_RGBA8 byte order,
# pow2 padding) via a procedural Sprite2D; then loads marker.ctex (Godot
# GST2 pack resource) through the stock CompressedTexture2D loader and
# churns a second copy to exercise C3D_TexDelete eviction.

var t := 0.0
var last_print := -10.0
var churn := 0.0
var churn_count := 0
var atlas_tex: Texture2D = null


func _ready() -> void:
	# Status bar (game y 230..238) self-reports script progress on the TOP
	# screen, since bottom-console OCR is awkward: magenta = script never
	# started, cyan = _ready entered, yellow = step-B texture set,
	# white = step-C ctex block finished, red/green/blue strips stay as-is.
	$Status.color = Color(0, 1, 1)
	# Main's own _draw() commands live on the PARENT canvas item, which sorts
	# before its ColorRect children; lift z so the FLIP_H test strip isn't
	# buried under the blue strip it lands on.
	z_index = 5
	print("PHASE1-STEPB: main.gd _ready OK, 3 RGB ColorRects in tree")
	# Runtime texture, NON-pow2 48x40 (padded to 64x64): TL=white TR=yellow
	# BL=green BR=magenta. Verifies Morton swizzle, GPU_RGBA8 byte order,
	# upright orientation, and pow2 UV scaling (content must fill the quad).
	var img = Image.new()
	var px = PackedByteArray()
	px.resize(48 * 40 * 4)
	for y in range(40):
		for x in range(48):
			var i = (y * 48 + x) * 4
			var left = x < 24
			var top = y < 20
			px[i] = 255 if (top or not left) else 0
			px[i + 1] = 255 if (top or left) else 0
			px[i + 2] = 255 if (top and left) or (not top and not left) else 0
			px[i + 3] = 255
	img.set_data(48, 40, false, Image.FORMAT_RGBA8, px)
	var tex = ImageTexture.new()
	# NOTE: ImageTexture in 4.3 exposes set_image(), NOT set_data() (that was
	# 3.x); and Image.create() is only static from 4.4+.
	tex.set_image(img)
	$Sprite.texture = tex
	$Sprite.position = Vector2(200.0, 160.0)
	$Status.color = Color(1, 1, 0)
	print("PHASE1-STEPB: ImageTexture set on Sprite2D (48x40 quad-color marker)")
	# Step C: load a real pack resource from the PCK through the in-tree
	# ResourceFormatLoaderCompressedTexture2D (Godot 4.3 GST2 container,
	# DATA_FORMAT_IMAGE RGBA8; no PNG/WebP codec modules in this template).
	# Zero platform code on the loading side: RS texture_2d_create feeds
	# the same TextureStorage3DS -> C3D_Tex upload path as Step B.
	# NOTE: the GDScript ResourceLoader singleton (core_bind) exposes exists()
	# and load(), but NOT get_resource_type() in 4.3; use ClassDB-free checks.
	print("PHASE1-STEPC: exists=", ResourceLoader.exists("res://marker.ctex"))
	var ctex = load("res://marker.ctex")
	if ctex == null:
		print("PHASE1-STEPC: FATAL ctex load returned null")
		return
	print("PHASE1-STEPC: loaded=", ctex,
		" class=", ctex.get_class(),
		" size=", ctex.get_width(), "x", ctex.get_height(),
		" fmt=", ctex.get_format(),
		" rid_valid=", ctex.get_rid() != RID())
	$SpriteCtex.texture = ctex
	$SpriteCtex.position = Vector2(200.0, 80.0)
	$Status.color = Color(1, 1, 1)
	print("PHASE1-STEPC: marker.ctex (64x64, alpha regions) on SpriteCtex")
	# Step D: AtlasTexture source-rects. In 4.3 AtlasTexture borrows the
	# atlas RID and reaches us as TYPE_RECT + CANVAS_RECT_REGION with
	# source = crop rect in true-texture pixels. Crops are chosen inside
	# the quadrant zones (marker split at x/y=32, blend band at x22..41
	# y27..36) so each has one unambiguous expected color.
	atlas_tex = ctex
	var a_red = AtlasTexture.new()
	a_red.atlas = ctex
	a_red.region = Rect2(6, 6, 20, 18)  # non-square pure RED
	$AtlasRed.texture = a_red
	var a_lime = AtlasTexture.new()
	a_lime.atlas = ctex
	a_lime.region = Rect2(38, 8, 18, 20)  # pure LIME
	$AtlasLime.texture = a_lime
	var a_bend = AtlasTexture.new()
	a_bend.atlas = ctex
	a_bend.region = Rect2(10, 24, 12, 16)  # rows: RED over BLUE (v-test)
	$AtlasVBend.texture = a_bend
	var a_white = AtlasTexture.new()
	a_white.atlas = ctex
	a_white.region = Rect2(32, 32, 30, 30)  # exact BR quadrant (no bleed)
	$AtlasWhite.texture = a_white
	$AtlasWhite.scale = Vector2(2, 2)  # quad must be 60x60, not 128 (atlas)
	print("PHASE1-STEPD: 4 AtlasTexture crops + FLIP_H raw rect wired")
	if atlas_tex != null:
		$FlipTest.texture = atlas_tex
	# ---- Step E clip test (E-1): clipper ColorRect cyan (150,140,90x50)
	# with clip_contents; child ColorRect bleeding to global
	# (130,126)-(260,204). With E-1 scissor implemented, cyan must stay
	# strictly inside x150..240, y140..190.
	var clipper := ColorRect.new()
	clipper.color = Color(0, 1, 1)
	clipper.position = Vector2(150, 140)
	clipper.size = Vector2(90, 50)
	clipper.mouse_filter = Control.MOUSE_FILTER_IGNORE
	clipper.clip_contents = true
	var bleed := ColorRect.new()
	bleed.color = Color(0, 1, 1)
	bleed.position = Vector2(-20, -14)
	bleed.size = Vector2(130, 78)
	clipper.add_child(bleed)
	# ---- E-2 C2 nested clip: inner clip_contents Control (10,10,30x30) +
	# orange child bleeding to (155,145)-(195,185). Effective clip must be
	# the intersection: orange visible only at x160..190, y150..180.
	var inner := Control.new()
	inner.position = Vector2(10, 10)
	inner.size = Vector2(30, 30)
	inner.mouse_filter = Control.MOUSE_FILTER_IGNORE
	inner.clip_contents = true
	var oni := ColorRect.new()
	oni.color = Color(1, 0.5, 0)
	oni.position = Vector2(-5, -5)
	oni.size = Vector2(40, 40)
	oni.mouse_filter = Control.MOUSE_FILTER_IGNORE
	inner.add_child(oni)
	clipper.add_child(inner)
	# ---- E-2 CLIP_IGNORE probe (magenta, bleeds outside clipper by design).
	var cis := Node2D.new()
	cis.set_script(load("res://clip_ignore_draw.gd"))
	clipper.add_child(cis)
	add_child(clipper)
	# ---- E-2 C6 flush sanity: unclipped magenta drawn AFTER the clipped
	# items, overlapping the clipper's top edge. If vertex flush/scissor
	# ordering were wrong it would lose its y133..139 band.
	var mag := ColorRect.new()
	mag.color = Color(1, 0, 1)
	mag.position = Vector2(225, 133)
	mag.size = Vector2(10, 10)
	mag.mouse_filter = Control.MOUSE_FILTER_IGNORE
	add_child(mag)
	# ---- E-2 Z-order matrix on the red strip band (y158..176).
	# Z1 tree order: M then Y then O -> orange top.
	var z1 := Node2D.new()
	z1.position = Vector2(12, 158)
	add_child(z1)
	for zc in [Color(1, 0, 1), Color(1, 1, 0), Color(1, 0.5, 0)]:
		var zr := ColorRect.new()
		zr.color = zc
		zr.size = Vector2(16, 16)
		zr.mouse_filter = Control.MOUSE_FILTER_IGNORE
		z1.add_child(zr)
	# Z2 z_index: orange z=0 first, yellow z=1 second, magenta z=-1 LAST in
	# tree -> yellow must top the stack and magenta be fully hidden.
	var z2 := Node2D.new()
	z2.position = Vector2(40, 158)
	add_child(z2)
	var z2a := ColorRect.new()
	z2a.color = Color(1, 0.5, 0)
	z2a.size = Vector2(16, 16)
	z2a.mouse_filter = Control.MOUSE_FILTER_IGNORE
	z2.add_child(z2a)
	var z2b := ColorRect.new()
	z2b.color = Color(1, 1, 0)
	z2b.size = Vector2(16, 16)
	z2b.mouse_filter = Control.MOUSE_FILTER_IGNORE
	z2b.z_index = 1
	z2.add_child(z2b)
	var z2c := ColorRect.new()
	z2c.color = Color(1, 0, 1)
	z2c.size = Vector2(16, 16)
	z2c.mouse_filter = Control.MOUSE_FILTER_IGNORE
	z2c.z_index = -1
	z2.add_child(z2c)
	# Z3 z_as_relative chain: parent z=5 (added FIRST) with orange child vs
	# yellow sibling added LAST at z=0 -> parent chain must win (orange top).
	var z3 := Node2D.new()
	z3.position = Vector2(65, 158)
	z3.z_index = 5
	add_child(z3)
	var z3a := ColorRect.new()
	z3a.color = Color(1, 0.5, 0)
	z3a.size = Vector2(16, 16)
	z3a.mouse_filter = Control.MOUSE_FILTER_IGNORE
	z3.add_child(z3a)
	var z3b := ColorRect.new()
	z3b.color = Color(1, 1, 0)
	z3b.position = Vector2(65, 158)
	z3b.size = Vector2(16, 16)
	z3b.mouse_filter = Control.MOUSE_FILTER_IGNORE
	add_child(z3b)
	# Z4 textured vs untextured mixed z: lime crop sprite z=1 added BEFORE a
	# yellow rect z=0 -> lime must render above yellow.
	if atlas_tex != null:
		var a_lime2 = AtlasTexture.new()
		a_lime2.atlas = ctex
		a_lime2.region = Rect2(38, 8, 14, 16)
		var z4 := Sprite2D.new()
		z4.texture = a_lime2
		z4.position = Vector2(98, 166)
		z4.z_index = 1
		add_child(z4)
	var z4r := ColorRect.new()
	z4r.color = Color(1, 1, 0)
	z4r.position = Vector2(90, 158)
	z4r.size = Vector2(16, 16)
	z4r.mouse_filter = Control.MOUSE_FILTER_IGNORE
	add_child(z4r)
	# Z7 modulate chain: parent modulate 0.5 x white child -> dim gray.
	var z7 := Node2D.new()
	z7.position = Vector2(110, 158)
	z7.modulate = Color(0.5, 0.5, 0.5)
	add_child(z7)
	var z7c := ColorRect.new()
	z7c.color = Color(1, 1, 1)
	z7c.size = Vector2(14, 14)
	z7c.mouse_filter = Control.MOUSE_FILTER_IGNORE
	z7.add_child(z7c)
	# Z5 CanvasLayer ordering: layer 1 white patch over SpriteCtex's blue
	# quadrant; layer -1 yellow patch over the green strip (below main
	# canvas, but nothing main draws there so it must still show).
	var lhi := CanvasLayer.new()
	lhi.layer = 1
	var lhir := ColorRect.new()
	lhir.color = Color(1, 1, 1)
	lhir.position = Vector2(190, 100)
	lhir.size = Vector2(12, 8)
	lhir.mouse_filter = Control.MOUSE_FILTER_IGNORE
	lhi.add_child(lhir)
	add_child(lhi)
	var llo := CanvasLayer.new()
	llo.layer = -1
	var llor := ColorRect.new()
	llor.color = Color(1, 1, 0)
	llor.position = Vector2(264, 212)
	llor.size = Vector2(14, 8)
	llor.mouse_filter = Control.MOUSE_FILTER_IGNORE
	llo.add_child(llor)
	add_child(llo)
	print("PHASE1-STEPE1: clip test nodes wired")
	# ---- E-3 mirror probes: one AtlasTexture crop Rect2(28,20,24,24) of
	# marker (content rows: RED|GREEN top, BLUE|WHITE bottom, 24x24).
	# scale.x=-1 (new det<0 path) must pixel-match flip_h (old flags path);
	# scale.y=-1 must pixel-match flip_v. Expected footprints (centered):
	#   P1 (130,50) scale(-1,1): x118..142 y38..62, H-swapped: G|R / W|B
	#   P2 (130,85) flip_h:      x118..142 y73..97, same as P1
	#   P3 (170,50) scale(1,-1): x158..182 y38..62, V-swapped: B|W / R|G
	#   P4 (170,85) flip_v:      x158..182 y73..97, same as P3
	var a_q = AtlasTexture.new()
	a_q.atlas = ctex
	a_q.region = Rect2(28, 20, 24, 24)
	var p1 := Sprite2D.new()
	p1.texture = a_q
	p1.position = Vector2(130, 50)
	p1.scale = Vector2(-1, 1)
	add_child(p1)
	var p2 := Sprite2D.new()
	p2.texture = a_q
	p2.position = Vector2(130, 85)
	p2.flip_h = true
	add_child(p2)
	var p3 := Sprite2D.new()
	p3.texture = a_q
	p3.position = Vector2(170, 50)
	p3.scale = Vector2(1, -1)
	add_child(p3)
	var p4 := Sprite2D.new()
	p4.texture = a_q
	p4.position = Vector2(170, 85)
	p4.flip_v = true
	add_child(p4)
	print("PHASE1-STEPE1: clip test nodes wired")


func _process(delta: float) -> void:
	t += delta
	# Pulse the green strip so the frame loop is visibly alive.
	$Green.color = Color(0, 1, 0) if int(t * 2) % 2 == 0 else Color(0, 0.4, 0)
	# Texture churn: every 2s assign a FRESH CompressedTexture2D (separate
	# instantiate() + load(), so a new RS texture RID each time) and drop
	# the old one. Old refcount hits zero -> CompressedTexture2D dtor ->
	# RS::free -> TextureStorage3DS::texture_free -> C3D_TexDelete. If
	# eviction were broken this leaks 16KB linear per cycle and the
	# EVICT console lines would be absent.
	churn += delta
	if churn >= 2.0:
		churn = 0.0
		# Resource.load() instances don't exist in 4.x GDScript; the
		# core_bind singleton's load() with CACHE_MODE_IGNORE yields a
		# FRESH CompressedTexture2D (new RS RID) on every call.
		var fresh = ResourceLoader.load("res://marker.ctex", "", ResourceLoader.CACHE_MODE_IGNORE)
		# NOTE: is_valid() is NOT a bound method in 4.x; test the Ref vs null.
		# Status bar is on-screen telemetry (bottom console rows 21+ are
		# clipped by the emulator window): orange = churn load failed,
		# lime = assignment alive and churning.
		if fresh != null:
			$SpriteChurn.texture = fresh
			churn_count += 1
			$Status.color = Color(0.5, 1, 0)
			if churn_count % 5 == 0:
				print("PHASE1-STEPC: churn ", churn_count, " (t=", t, ")")
		else:
			$Status.color = Color(1, 0.5, 0)
			print("PHASE1-STEPC: churn load FAILED")
	if t - last_print >= 10.0:
		last_print = t
		print("PHASE1-STEPB: alive t=", t)
