extends Node2D
# 3DGodotS Phase 1 Step B: proves real scene data flows through
# RasterizerCanvas3DS::canvas_render_items and settles the R/B channel
# packing question (Red/Green/Blue strips must read correctly way round).
# Also exercises the runtime texture upload path (PICA Morton swizzle,
# GPU_RGBA8 byte order, pow2 padding) via a Sprite2D + ImageTexture.

var t := 0.0
var last_print := -10.0


func _ready() -> void:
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
	print("PHASE1-STEPB: ImageTexture set on Sprite2D (48x40 quad-color marker)")


func _process(delta: float) -> void:
	t += delta
	# Pulse the green strip so the frame loop is visibly alive.
	$Green.color = Color(0, 1, 0) if int(t * 2) % 2 == 0 else Color(0, 0.4, 0)
	if t - last_print >= 10.0:
		last_print = t
		print("PHASE1-STEPB: alive t=", t)
