extends Sprite2D
# Step D flip test (last sibling => renders above the ColorRect strips it
# overlaps). Uses the node's own `texture` (assigned by main.gd _ready from
# the shared marker ctex) - a separate @export would never be set and would
# silently skip all drawing. Two 42x12 strips of the horizontal RED|LIME
# crop y10..21:
#   A: positive rect anchored x285 -> baseline: RED left, LIME right,
#      footprint x285..327 exactly (proves plain region draw raw path).
#   B: negative-width rect position x340. Godot 4 cull normalizes size and
#      sets CANVAS_RECT_FLIP_H; renderer_canvas_render_rd.cpp re-normalizes
#      footprints position-first, so expected footprint is x340..382 with
#      mirrored content LIME|RED. If it lands at x298..340 instead, negative
#      rects anchor at the far edge (pos must be offset by size).
# Strips sit over the blue column (x280..400) so red/lime are unambiguous.


func _draw() -> void:
	if texture == null:
		return
	draw_texture_rect_region(texture, Rect2(Vector2(285, 196), Vector2(42, 12)),
			Rect2(10, 10, 42, 12))
	draw_texture_rect_region(texture, Rect2(Vector2(340, 212), Vector2(-42, 12)),
			Rect2(10, 10, 42, 12))
