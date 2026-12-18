/**************************************************************************/
/*  rasterizer_3ds.h                                                      */
/**************************************************************************/
/*  3DGodotS - Phase 1: minimal citro2d-backed canvas renderer.           */
/*  Compositor extends RasterizerDummy; the canvas overrides              */
/*  canvas_render_items() to draw Godot 2D commands through citro2d on    */
/*  GFX_TOP (400x240). Bottom screen stays the libctru debug console.     */
/**************************************************************************/

#ifndef RASTERIZER_3DS_H
#define RASTERIZER_3DS_H

#include "servers/rendering/dummy/rasterizer_dummy.h"
#include "servers/rendering/dummy/storage/texture_storage.h"

#include <citro2d.h>

/* ---------------------------------------------------------------------- */
/*  Canvas rasterizer: turns RendererCanvasRender::Item command queues    */
/*  into citro2d draw calls.                                              */
/* ---------------------------------------------------------------------- */

class RasterizerCanvas3DS : public RasterizerCanvasDummy {
public:
	// citro2d color: packed RGBA8.
	static inline u32 _color_to_c2d(const Color &p_color) {
		return C2D_Color32(
				(uint8_t)(CLAMP(p_color.r, 0, 1) * 255),
				(uint8_t)(CLAMP(p_color.g, 0, 1) * 255),
				(uint8_t)(CLAMP(p_color.b, 0, 1) * 255),
				(uint8_t)(CLAMP(p_color.a, 0, 1) * 255));
	}

private:
	// Polygons pushed by the engine through request_polygon().
	struct StoredPolygon {
		Vector<Point2> points;
		Vector<Color> colors;
		Vector<Point2> uvs;
		Vector<int> indices;
	};
	HashMap<PolygonID, StoredPolygon> polygon_store;
	PolygonID next_polygon_id = 1;

	PolygonID request_polygon(const Vector<int> &p_indices, const Vector<Point2> &p_points, const Vector<Color> &p_colors, const Vector<Point2> &p_uvs = Vector<Point2>(), const Vector<int> &p_bones = Vector<int>(), const Vector<float> &p_weights = Vector<float>()) override {
		PolygonID id = next_polygon_id++;
		StoredPolygon sp;
		sp.points = p_points;
		sp.colors = p_colors;
		sp.uvs = p_uvs;
		sp.indices = p_indices;
		polygon_store[id] = sp;
		return id;
	}

	void free_polygon(PolygonID p_polygon) override {
		polygon_store.erase(p_polygon);
	}

	// GPU texture cached from a Godot texture RID.
	struct CitroTexture {
		C3D_Tex tex;
		Tex3DS_SubTexture subtex;
		Size2i size; // original (unpadded) image size
		Ref<Image> source; // keep alive / detect updates
	};
	HashMap<RID, CitroTexture> texture_cache;

	static inline uint32_t _next_pow2(uint32_t v) {
		v--;
		v |= v >> 1;
		v |= v >> 2;
		v |= v >> 4;
		v |= v >> 8;
		v |= v >> 16;
		return v + 1;
	}

	// Upload a Godot texture RID into a citro2d-drawable C3D_Tex.
	// Rows are flipped on upload so that subtex.top (higher v) maps to
	// the image's first (top) row, matching Godot's Y-down convention.
	CitroTexture *_get_citro_texture(RID p_rid) {
		RendererDummy::TextureStorage *ts = RendererDummy::TextureStorage::get_singleton();
		if (!ts || !ts->owns_texture(p_rid)) {
			return nullptr;
		}
		if (texture_cache.has(p_rid)) {
			return &texture_cache[p_rid];
		}
		Ref<Image> img = ts->texture_2d_get(p_rid);
		if (img.is_null() || img->is_empty()) {
			return nullptr;
		}
		if (img->is_compressed()) {
			img = img->duplicate();
			img->decompress();
		}
		if (img->get_format() != Image::FORMAT_RGBA8) {
			img = img->duplicate();
			img->convert(Image::FORMAT_RGBA8);
		}
		int w = img->get_width();
		int h = img->get_height();
		uint32_t pw = _next_pow2(MAX(w, 1));
		uint32_t ph = _next_pow2(MAX(h, 1));

		CitroTexture ct;
		if (!C3D_TexInit(&ct.tex, pw, ph, GPU_RGBA8)) {
			return nullptr;
		}
		Vector<uint8_t> data;
		data.resize(pw * ph * 4); // zero-filled = transparent
		uint8_t *dst = data.ptrw();
		const uint8_t *src = img->get_data().ptr();
		for (int y = 0; y < h; y++) {
			// flip: Godot row y -> buffer row (h - 1 - y)
			memcpy(dst + (size_t)(h - 1 - y) * pw * 4, src + (size_t)y * w * 4, (size_t)w * 4);
		}
		C3D_TexUpload(&ct.tex, data.ptr());
		C3D_TexSetFilter(&ct.tex, GPU_NEAREST, GPU_NEAREST);
		C3D_TexSetWrap(&ct.tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);

		ct.size = Size2i(w, h);
		ct.source = img;
		ct.subtex = (Tex3DS_SubTexture){ 0, 0, 0.0f, 1.0f, 1.0f, 0.0f };
		ct.subtex.width = w;
		ct.subtex.height = h;
		ct.subtex.left = 0.0f;
		ct.subtex.top = 1.0f;
		ct.subtex.right = 1.0f;
		ct.subtex.bottom = 0.0f;

		texture_cache[p_rid] = ct;
		return &texture_cache[p_rid];
	}

	void _draw_textured_rect(CitroTexture *p_tex, const Rect2 &p_rect, const Rect2 &p_source, const Transform2D &p_xf, const Color &p_modulate) {
		C2D_Image image;
		Tex3DS_SubTexture sub = p_tex->subtex;
		// Sub-rect in v-down space (see upload flip): top edge y -> v = 1 - y/h.
		if (p_source.size.x > 0 && p_source.size.y > 0 && p_tex->size.x > 0 && p_tex->size.y > 0) {
			float sx = p_source.position.x / (float)p_tex->size.x;
			float sy = p_source.position.y / (float)p_tex->size.y;
			sub.left = sx;
			sub.right = MIN(sx + p_source.size.x / (float)p_tex->size.x, 1.0f);
			sub.top = 1.0f - sy;
			sub.bottom = MAX(1.0f - (sy + p_source.size.y / (float)p_tex->size.y), 0.0f);
		}
		image.tex = &p_tex->tex;
		image.subtex = &sub;

		// Decompose the affine transform into pos / scale / rotation.
		Vector2 bx = p_xf.columns[0];
		Vector2 by = p_xf.columns[1];
		float scale_x = bx.length();
		float scale_y = by.length();
		float angle = 0.0f;
		if (scale_x > 0.0001f) {
			angle = Math::atan2(bx.y, bx.x);
		}
		if (scale_x < 0.0001f) {
			scale_x = 0.0001f;
		}
		if (scale_y < 0.0001f) {
			scale_y = 0.0001f;
		}
		// Godot rect is in item space; scale by the basis lengths and place
		// the (unrotated) top-left at the transformed origin.
		Vector2 pos = p_xf.xform(p_rect.position);
		float draw_w = p_rect.size.x * scale_x;
		float draw_h = p_rect.size.y * scale_y;

		C2D_ImageTint tint;
		// Multiply-tint the texture by Godot's modulate (default tint mode
		// in citro2d is multiply).
		C2D_PlainImageTint(&tint, _color_to_c2d(p_modulate), 1.0f);
		// DrawImageAt places the top-left at (x, y) and rotates CCW around
		// the quad center; rotate the position around that center so the
		// quad stays anchored on its Godot rect origin as closely as the
		// citro2d pivot model allows (good enough for Phase 1).
		float cx = pos.x + draw_w / 2.0f;
		float cy = pos.y + draw_h / 2.0f;
		if (angle != 0.0f) {
			float dx = draw_w / 2.0f;
			float dy = draw_h / 2.0f;
			float rx = dx * Math::cos(angle) + dy * Math::sin(angle);
			float ry = dy * Math::cos(angle) - dx * Math::sin(angle);
			pos = Vector2(cx - rx, cy - ry);
		}
		C2D_DrawImageAt(image, pos.x, pos.y, 0.0f, &tint, scale_x, scale_y);
	}

	// Draw an arbitrary (possibly rotated) quad as two vertex-colored triangles.
	void _draw_quad(const Rect2 &p_rect, const Transform2D &p_xf, const Color &p_color) {
		u32 clr = _color_to_c2d(p_color);
		Vector2 a = p_xf.xform(p_rect.position);
		Vector2 b = p_xf.xform(Vector2(p_rect.get_end().x, p_rect.position.y));
		Vector2 c = p_xf.xform(p_rect.get_end());
		Vector2 d = p_xf.xform(Vector2(p_rect.position.x, p_rect.get_end().y));
		C2D_DrawTriangle(a.x, a.y, clr, b.x, b.y, clr, c.x, c.y, clr, 0.0f);
		C2D_DrawTriangle(a.x, a.y, clr, c.x, c.y, clr, d.x, d.y, clr, 0.0f);
	}

	void _render_item(Item *p_item, const Transform2D &p_canvas_transform, const Color &p_modulate) {
		Transform2D xf = p_canvas_transform * p_item->final_transform;
		Color mod = p_modulate * p_item->final_modulate;

		for (Item::Command *cmd = p_item->commands; cmd; cmd = cmd->next) {
			switch (cmd->type) {
				case Item::Command::TYPE_TRANSFORM: {
					Item::CommandTransform *ct = static_cast<Item::CommandTransform *>(cmd);
					xf = p_canvas_transform * p_item->final_transform * ct->xform;
				} break;
				case Item::Command::TYPE_RECT: {
					Item::CommandRect *cr = static_cast<Item::CommandRect *>(cmd);
					Color col = mod * cr->modulate;
					if (cr->texture.is_valid()) {
						CitroTexture *tex = _get_citro_texture(cr->texture);
						if (tex) {
							_draw_textured_rect(tex, cr->rect, cr->source, xf, col);
							break;
						}
					}
					_draw_quad(cr->rect, xf, col);
				} break;
				case Item::Command::TYPE_POLYGON: {
					Item::CommandPolygon *cp = static_cast<Item::CommandPolygon *>(cmd);
					StoredPolygon *sp = polygon_store.getptr(cp->polygon.polygon_id);
					if (!sp) {
						break;
					}
					const Vector<Point2> &points = sp->points;
					const Vector<Color> &colors = sp->colors;
					const Vector<int> &indices = sp->indices;
					int pc = points.size();
					if (pc < 3) {
						break;
					}
					auto pt = [&](int i) -> Vector2 { return xf.xform(points[i]); };
					auto cl = [&](int i) -> u32 { return _color_to_c2d(mod * (i < colors.size() ? colors[i] : Color(1, 1, 1, 1))); };
					if (cp->primitive == RS::PRIMITIVE_TRIANGLES) {
						if (indices.size() > 0) {
							for (int i = 0; i + 2 < indices.size(); i += 3) {
								int i0 = indices[i], i1 = indices[i + 1], i2 = indices[i + 2];
								Vector2 v0 = pt(i0), v1 = pt(i1), v2 = pt(i2);
								C2D_DrawTriangle(v0.x, v0.y, cl(i0), v1.x, v1.y, cl(i1), v2.x, v2.y, cl(i2), 0.0f);
							}
						} else {
							for (int i = 0; i + 2 < pc; i += 3) {
								Vector2 v0 = pt(i), v1 = pt(i + 1), v2 = pt(i + 2);
								C2D_DrawTriangle(v0.x, v0.y, cl(i), v1.x, v1.y, cl(i + 1), v2.x, v2.y, cl(i + 2), 0.0f);
							}
						}
					} else if (cp->primitive == RS::PRIMITIVE_TRIANGLE_STRIP) {
						for (int i = 0; i + 2 < pc; i++) {
							Vector2 v0 = pt(i), v1 = pt(i + 1), v2 = pt(i + 2);
							if (i & 1) {
								C2D_DrawTriangle(v0.x, v0.y, cl(i), v2.x, v2.y, cl(i + 2), v1.x, v1.y, cl(i + 1), 0.0f);
							} else {
								C2D_DrawTriangle(v0.x, v0.y, cl(i), v1.x, v1.y, cl(i + 1), v2.x, v2.y, cl(i + 2), 0.0f);
							}
						}
					}
				} break;
				default:
					// TYPE_NINEPATCH / PRIMITIVE / MESH / MULTIMESH / PARTICLES /
					// CLIP_IGNORE / ANIMATION_SLICE: not yet supported (Phase 1+).
					break;
			}
		}
	}

	void canvas_render_items(RID p_to_render_target, Item *p_item_list, const Color &p_modulate, Light *p_light_list, Light *p_directional_list, const Transform2D &p_canvas_transform, RS::CanvasItemTextureFilter p_default_filter, RS::CanvasItemTextureRepeat p_default_repeat, bool p_snap_2d_vertices_to_pixel, bool &r_sdf_used, RenderingMethod::RenderInfo *r_render_info = nullptr) override {
		r_sdf_used = false;
		Item *item = p_item_list;
		while (item) {
			if (item->visible) {
				_render_item(item, p_canvas_transform, p_modulate);
			}
			item = item->next;
		}
	}

public:
	~RasterizerCanvas3DS() {
		for (KeyValue<RID, CitroTexture> &E : texture_cache) {
			C3D_TexDelete(&E.value.tex);
		}
		texture_cache.clear();
	}
};

/* ---------------------------------------------------------------------- */
/*  Compositor: owns the citro2d frame cycle on GFX_TOP.                  */
/* ---------------------------------------------------------------------- */

class Rasterizer3DS : public RasterizerDummy {
private:
	RasterizerCanvas3DS canvas3ds;
	C3D_RenderTarget *top_screen = nullptr;
	bool citro_ready = false;

	// Phase 1 Step A smoke test: hardcoded magenta quad proving the
	// C3D/C2D pipeline + GFX_TOP output path works end to end.
	bool smoke_quad_enabled = true;

public:
	RendererCanvasRender *get_canvas() override { return &canvas3ds; }

	void initialize() override {
		// gfxInitDefault() + consoleInit(GFX_BOTTOM) already ran in
		// OS_3DS::initialize_core(); the bottom screen stays the debug console.
		citro_ready = C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
		if (citro_ready) {
			C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
			C2D_Prepare();
			top_screen = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
		}
	}

	void begin_frame(double frame_step) override {
		RasterizerDummy::begin_frame(frame_step);
		if (!citro_ready || !top_screen) {
			return;
		}
		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
		{
			Color bg = RendererDummy::TextureStorage::get_singleton()->get_default_clear_color();
			C3D_RenderTargetClear(top_screen, C3D_CLEAR_ALL, RasterizerCanvas3DS::_color_to_c2d(bg), 0);
		}
		C2D_SceneBegin(top_screen);
		if (smoke_quad_enabled) {
			// Magenta smoke quad, top-left of GFX_TOP (400x240).
			C2D_DrawRectSolid(20, 20, 0.0f, 120, 80, C2D_Color32(255, 0, 255, 255));
		}
	}

	void end_frame(bool p_swap_buffers) override {
		if (citro_ready && top_screen) {
			// C3D_FrameEnd swaps the top/bottom LCDs (and waits for VBlank via
			// C3D_FrameBegin SYNCDRAW); DisplayServer::swap_buffers is a no-op.
			C3D_FrameEnd(0);
		} else {
			RasterizerDummy::end_frame(p_swap_buffers);
		}
	}

	void finalize() override {
		if (citro_ready) {
			C2D_Fini();
			C3D_Fini();
			citro_ready = false;
		}
		RasterizerDummy::finalize();
	}

	static RendererCompositor *_create_current() {
		return memnew(Rasterizer3DS);
	}

	static void make_current() {
		RendererCompositor::_create_func = _create_current;
		RendererCompositor::low_end = false;
	}

	Rasterizer3DS() {}
	~Rasterizer3DS() {}
};

#endif // RASTERIZER_3DS_H
