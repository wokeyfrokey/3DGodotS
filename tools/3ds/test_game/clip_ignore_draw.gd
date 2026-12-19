extends Node2D
# E-2 CLIP_IGNORE probe: lives inside the clipping ColorRect but issues
# canvas_item_add_clip_ignore before its draw_rect, so the rect must bleed
# OUTSIDE the clipper (magenta pixels at x144..149, y134..139).

func _draw() -> void:
	RenderingServer.canvas_item_add_clip_ignore(get_canvas_item(), true)
	draw_rect(Rect2(-6, -6, 14, 14), Color(1, 0, 1))
