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
#include <stdio.h>

/* ---------------------------------------------------------------------- */
/*  Canvas rasterizer: turns RendererCanvasRender::Item command queues    */
/*  into citro2d draw calls.                                              */
/* ---------------------------------------------------------------------- */

class RasterizerCanvas3DS : public RasterizerCanvasDummy {
public:
	// RasterizerDummy's base `canvas` member is constructed before ours and
	// grabs RendererCanvasRender::singleton (its ctor ERR_FAILs for us, so
	// Item::Polygon::create/free would route polygons into the dummy's
	// no-op store). Re-register so the polygon pool lives here.
	RasterizerCanvas3DS() { singleton = this; }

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
		Size2i padded; // pow2 texture dimensions actually uploaded
		int subtex_width = 0;
		int subtex_height = 0;
		Ref<Image> source; // keep alive / detect updates
	};
	HashMap<RID, CitroTexture> texture_cache;
	// E-1: last clip rect applied to the hardware scissor (empty = off).
	Rect2 current_clip;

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
	// Data rows are NOT flipped: citro2d maps the quad top to
	// subtex.bottom = v0 = first data row = image top row.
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
		// NO vertical flip: with subtex top=1.0 (see below) the quad's top
		// edge samples v=1.0 = the FIRST data row = image top row (verified
		// with the 48x40/64x64 quadrant sprites). Each texel u32 is
		// byte-swapped: PICA GPU_RGBA8 reads 0xRRGGBBAA (memory [A,B,G,R]),
		// Godot stores [R,G,B,A].
		for (int y = 0; y < h; y++) {
			uint32_t *d = (uint32_t *)(dst + (size_t)y * pw * 4);
			const uint32_t *s = (const uint32_t *)(src + (size_t)y * w * 4);
			for (int x = 0; x < w; x++) {
				d[x] = __builtin_bswap32(s[x]);
			}
		}
		// PICA SWIZZLE_2D (what C3D_TexInit allocates): 8x8 tiles stored
		// row-major, Morton-interleaved inside each tile. GBATEK pixel
		// address: YyyyyXxxxxyxyxyx -> bit0=x0 bit1=y0 bit2=x1 bit3=y1
		// bit4=x2 bit5=y2 (verified against its 8x8 worked example).
		Vector<uint8_t> swizzled;
		swizzled.resize(pw * ph * 4);
		uint8_t *sw = swizzled.ptrw();
		const uint32_t tiles_w = pw >> 3;
		for (uint32_t y = 0; y < ph; y++) {
			for (uint32_t x = 0; x < pw; x++) {
				uint32_t intra = (x & 1) | ((y & 1) << 1) | ((x & 2) << 1) |
						((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3);
				size_t src_off = (((size_t)y * pw) + x) * 4;
				size_t dst_off = ((((size_t)(y >> 3) * tiles_w + (x >> 3)) << 6) | intra) * 4;
				memcpy(sw + dst_off, dst + src_off, 4);
			}
		}
		C3D_TexUpload(&ct.tex, swizzled.ptr());
		if (w != (int)pw || h != (int)ph) {
			// Follow the Tex3DS_TextureImport convention for pow2-padded
			// sources: the sub-texture pixel extent is the PADDED size and
			// the UV bounds select the content corner. _draw_textured_rect
			// compensates the draw scale so the quad still matches Godot's
			// rect size.
			ct.subtex_width = pw;
			ct.subtex_height = ph;
		} else {
			ct.subtex_width = w;
			ct.subtex_height = h;
		}
		C3D_TexSetFilter(&ct.tex, GPU_NEAREST, GPU_NEAREST);
		C3D_TexSetWrap(&ct.tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);

		ct.size = Size2i(w, h);
		ct.padded = Size2i(pw, ph);
		ct.source = img;
		ct.subtex = (Tex3DS_SubTexture){ 0, 0, 0.0f, 0.0f, 0.0f, 0.0f };
		ct.subtex.width = ct.subtex_width;
		ct.subtex.height = ct.subtex_height;
		// PICA v=1.0 is the FIRST data row (verified with pow2 64x64:
		// top=1/bottom=0 renders upright). Content rows [0,h) therefore
		// live in v [1-h/ph, 1]; u=0 is the first column, content in [0,w].
		ct.subtex.left = 0.0f;
		ct.subtex.top = 1.0f;
		ct.subtex.right = w / (float)pw;
		ct.subtex.bottom = 1.0f - h / (float)ph;

		texture_cache[p_rid] = ct;
		return &texture_cache[p_rid];
	}

	public:
	// Drop the GPU copy of a Godot texture (freed/updated/replaced upstream).
	// The next _get_citro_texture() re-imports from the fresh Image.
	void invalidate_texture(RID p_rid) {
		if (!texture_cache.has(p_rid)) {
			return;
		}
		CitroTexture &ct = texture_cache[p_rid];
		C3D_TexDelete(&ct.tex);
		texture_cache.erase(p_rid);
		// Bounded console proof for the Step C churn test (eviction really
		// frees the C3D_Tex; silent once the log quota is spent).
		static int evict_count = 0;
		if (evict_count < 10) {
			evict_count++;
			printf("PHASE1-STEPC: C3D_TexDelete RID=%llu (cache_size=%d)\n",
					(unsigned long long)p_rid.get_id(), (int)texture_cache.size());
		}
	}

	void _draw_textured_rect(CitroTexture *p_tex, const Rect2 &p_rect, const Rect2 &p_source, uint32_t p_flags, const Transform2D &p_xf, const Color &p_modulate) {
		C2D_Image image;
		Tex3DS_SubTexture sub = p_tex->subtex;
		// PICA v space is inverted (v=1 -> first data row; see upload):
		// quad top takes subtex.top, bottom takes subtex.bottom. Source
		// rects are in Godot's row-down texture space.
		// CANVAS_RECT_REGION: `p_source` selects the crop (AtlasTexture /
		// draw_texture_rect_region path); the quad extent stays subtex
		// width/height so the compensating draw scale below maps it onto
		// p_rect.size exactly.
		// CANVAS_RECT_TILE / TRANSPOSE cannot be expressed with a
		// clamped citro2d sub-texture: not yet supported (Phase 1+).
		if (p_source.size.x > 0 && p_source.size.y > 0 && p_tex->size.x > 0 && p_tex->size.y > 0) {
			float pw = (float)p_tex->padded.x;
			float ph = (float)p_tex->padded.y;
			float sx = p_source.position.x;
			float sy = p_source.position.y;
			float sw = p_source.size.x;
			float sh = p_source.size.y;
			sub.left = sx / pw;
			sub.right = MIN(sx + sw, (float)p_tex->size.x) / pw;
			sub.top = 1.0f - sy / ph;
			sub.bottom = 1.0f - MIN(sy + sh, (float)p_tex->size.y) / ph;
		}
		// Keep top > bottom always: citro3d treats a subtexture with
		// top < bottom as quarter-turn CCW rotated (Tex3DS_SubTextureRotated),
		// so FLIP_V must NOT swap the v bounds. Flips are expressed the
		// citro2d-native way below: negative draw scale (base.h documents
		// "negative values apply a ... flip"), and C2D_DrawImage swaps the
		// UV corners when pos.w/h < 0 while C2Di_CalcQuad uses fabs so the
		// quad geometry (position + size) is unaffected.
		image.tex = &p_tex->tex;
		image.subtex = &sub;

		// E-3: axis-aligned MIRRORED basis (negative determinant, e.g.
		// Sprite2D with scale.x=-1) must not be decomposed through
		// atan2(bx.y,bx.x): a flipped first basis vector evaluates to PI and
		// the rotation anchoring below displaces pos by +draw_w. Draw the
		// transformed AABB instead, carrying the mirror as a citro2d-native
		// negative draw scale (pixel-parity with the CANVAS_RECT_FLIP_*
		// flags, which take the proven Step D path). Shear/rotation+mirror
		// (non-axis-aligned) still falls through to the old path.
		{
			Vector2 mbx = p_xf.columns[0];
			Vector2 mby = p_xf.columns[1];
			float mdet = mbx.x * mby.y - mbx.y * mby.x;
			if (mdet < -0.0001f && Math::abs(mbx.y) < 0.0001f && Math::abs(mby.x) < 0.0001f) {
				float ex = p_rect.size.x * Math::abs(mbx.x);
				float ey = p_rect.size.y * Math::abs(mby.y);
				Vector2 mc = p_xf.xform(p_rect.position + p_rect.size * 0.5f);
				float msx = sub.width > 0 ? ex / (float)sub.width : ex;
				float msy = sub.height > 0 ? ey / (float)sub.height : ey;
				if (mbx.x < 0) {
					msx = -msx;
				}
				if (mby.y < 0) {
					msy = -msy;
				}
				if (p_flags & CANVAS_RECT_FLIP_H) {
					msx = -msx;
				}
				if (p_flags & CANVAS_RECT_FLIP_V) {
					msy = -msy;
				}
				C2D_ImageTint mtint;
				C2D_PlainImageTint(&mtint, _color_to_c2d(p_modulate), 1.0f);
				C2D_DrawImageAt(image, mc.x - ex / 2.0f, mc.y - ey / 2.0f, 0.0f, &mtint, msx, msy);
				return;
			}
		}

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
		// citro2d quad size = subtex.width/height × scale, and for padded
		// pow2 textures subtex.width is the padded size, so compensate.
		if (sub.width > 0) {
			scale_x = draw_w / (float)sub.width;
		}
		if (sub.height > 0) {
			scale_y = draw_h / (float)sub.height;
		}
		// citro2d-native flips (see comment above).
		if (p_flags & CANVAS_RECT_FLIP_H) {
			scale_x = -scale_x;
		}
		if (p_flags & CANVAS_RECT_FLIP_V) {
			scale_y = -scale_y;
		}
		// (Mirror bases with |bx.y| or |by.x| above eps = rotation+mirror or
		// shear: not yet supported correctly, see the E-3 block above.)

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

	// Apply (or clear) the hardware scissor for a screen-space clip rect.
	// Only touches GPU state when the rect actually changes. C3D_SetScissor
	// args are in the PICA's native 240x400 bottom-left space with axes
	// swapped vs the 400x240 top screen (E-0 hardware-verified law: a call
	// (p1,p2,p3,p4) leaves x in [400-p4,400-p2], y_top in [240-p3,240-p1]
	// visible), so clip to screen rect [L,R]x[T,B] via (240-B,400-R,240-T,
	// 400-L). citro2d batches vertices, so C2D_Flush() is mandatory BEFORE
	// the state change so the previous batch keeps its own clip.
	void _apply_clip(const Rect2 &p_clip) {
		if (p_clip == current_clip) {
			return;
		}
		C2D_Flush();
		bool clipped = false;
		if (p_clip.size.x > 0 && p_clip.size.y > 0) {
			int L = MAX((int)p_clip.position.x, 0);
			int T = MAX((int)p_clip.position.y, 0);
			int R = MIN((int)(p_clip.position.x + p_clip.size.x), 400);
			int B = MIN((int)(p_clip.position.y + p_clip.size.y), 240);
			if (L < R && T < B) {
				C3D_SetScissor(GPU_SCISSOR_NORMAL, 240 - B, 400 - R, 240 - T, 400 - L);
				clipped = true;
			}
		}
		if (!clipped) {
			C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
		}
		current_clip = p_clip;
	}

	void _render_item(Item *p_item, const Transform2D &p_canvas_transform, const Color &p_modulate) {
		// ---- E-1: per-item scissor. Cull pre-intersects ALL nested clips
		// into final_clip_owner->final_clip_rect, so one C3D_SetScissor per
		// item suffices (no clip stack). TYPE_CLIP_IGNORE commands are not
		// yet honored (they draw under the active clip; Phase 1+).
		Rect2 clip; // empty = unclipped
		if (p_item->final_clip_owner) {
			// final_clip_rect is in canvas (item-absolute) space; the
			// canvas transform maps it to the screen we're rasterizing.
			clip = p_canvas_transform.xform(p_item->final_clip_owner->final_clip_rect);
			if (clip.size.x < 1.0f || clip.size.y < 1.0f) {
				return; // fully clipped away: nothing of this item shows
			}
		}
		_apply_clip(clip);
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
							_draw_textured_rect(tex, cr->rect, cr->source, cr->flags, xf, col);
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
				case Item::Command::TYPE_CLIP_IGNORE: {
					// E-2: honor clip_ignore by dropping the scissor for this
					// item's remaining commands (mirrors the RD renderer's
					// one-way flag). Next item re-applies its own clip via
					// _apply_clip's change detection.
					Item::CommandClipIgnore *ci = static_cast<Item::CommandClipIgnore *>(cmd);
					if (ci->ignore) {
						_apply_clip(Rect2());
					}
				} break;
				default:
					// TYPE_NINEPATCH / PRIMITIVE / MESH / MULTIMESH / PARTICLES /
					// ANIMATION_SLICE: not yet supported (Phase 1+).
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
		// Never leak the last item's clip into the next pass or the frame.
		_apply_clip(Rect2());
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
/*  Texture storage: dummy + valid render-target RIDs.                    */
/*                                                                        */
/*  RendererViewport::draw_viewports() skips any viewport whose          */
/*  render_target RID is invalid (renderer_viewport.cpp ~line 704).      */
/*  The stock dummy storage returns RID() from render_target_create(),   */
/*  so the root viewport would never reach _draw_viewport() and          */
/*  canvas_render_items() would never be called. Hand out opaque token   */
/*  RIDs (no GPU resources; we draw direct-to-screen) and claim the      */
/*  target was "used" so WHEN_VISIBLE root viewports stay visible.       */
/* ---------------------------------------------------------------------- */

class TextureStorage3DS : public RendererDummy::TextureStorage {
public:
	struct RenderTargetToken {};

private:
	RID_PtrOwner<RenderTargetToken> rt_owner;
	RasterizerCanvas3DS *canvas = nullptr;
	// The dummy base stores the image once at initialize() and ignores
	// texture_2d_update(), which would make ImageTexture.update() draw stale
	// pixels. Keep our own latest-image map and serve it from texture_2d_get.
	HashMap<RID, Ref<Image>> image_store;

public:
	// Citrio GPU textures live in the canvas cache; evict there whenever the
	// base storage drops/refreshes a texture RID, else linear-heap C3D_Tex
	// allocations leak and stale RID reuse draws garbage.
	void set_canvas(RasterizerCanvas3DS *p_canvas) { canvas = p_canvas; }

	void texture_2d_initialize(RID p_texture, const Ref<Image> &p_image) override {
		if (canvas) {
			canvas->invalidate_texture(p_texture);
		}
		if (p_image.is_valid()) {
			image_store[p_texture] = p_image->duplicate();
		}
		RendererDummy::TextureStorage::texture_2d_initialize(p_texture, p_image);
	}

	void texture_free(RID p_rid) override {
		if (canvas) {
			canvas->invalidate_texture(p_rid);
		}
		image_store.erase(p_rid);
		RendererDummy::TextureStorage::texture_free(p_rid);
	}

	void texture_2d_update(RID p_texture, const Ref<Image> &p_image, int p_layer = 0) override {
		if (canvas) {
			canvas->invalidate_texture(p_texture);
		}
		if (p_image.is_valid()) {
			image_store[p_texture] = p_image->duplicate();
		}
	}

	Ref<Image> texture_2d_get(RID p_texture) const override {
		if (image_store.has(p_texture)) {
			return image_store[p_texture];
		}
		return RendererDummy::TextureStorage::texture_2d_get(p_texture);
	}

	void texture_replace(RID p_texture, RID p_by_texture) override {
		if (canvas) {
			canvas->invalidate_texture(p_texture);
			canvas->invalidate_texture(p_by_texture);
		}
		if (image_store.has(p_by_texture)) {
			image_store[p_texture] = image_store[p_by_texture];
		}
		RendererDummy::TextureStorage::texture_replace(p_texture, p_by_texture);
	}

	RID render_target_create() override {
		RenderTargetToken *tok = memnew(RenderTargetToken);
		return rt_owner.make_rid(tok);
	}

	void render_target_free(RID p_rid) override {
		RenderTargetToken *tok = rt_owner.get_or_null(p_rid);
		if (tok) {
			rt_owner.free(p_rid);
			memdelete(tok);
		}
	}

	bool render_target_was_used(RID p_render_target) const override { return true; }

	~TextureStorage3DS() {
		List<RID> owned;
		rt_owner.get_owned_list(&owned);
		for (const RID &E : owned) {
			RenderTargetToken *tok = rt_owner.get_or_null(E);
			rt_owner.free(E);
			if (tok) {
				memdelete(tok);
			}
		}
	}
};

/* ---------------------------------------------------------------------- */
/*  Compositor: owns the citro2d frame cycle on GFX_TOP.                  */
/* ---------------------------------------------------------------------- */

class Rasterizer3DS : public RasterizerDummy {
private:
	RasterizerCanvas3DS canvas3ds;
	TextureStorage3DS texture_storage_3ds;
	C3D_RenderTarget *top_screen = nullptr;
	bool citro_ready = false;

public:
	RendererCanvasRender *get_canvas() override { return &canvas3ds; }
	RendererTextureStorage *get_texture_storage() override { return &texture_storage_3ds; }

	void initialize() override {
		texture_storage_3ds.set_canvas(&canvas3ds);
		// gfxInitDefault() + consoleInit(GFX_BOTTOM) already ran in
		// OS_3DS::initialize_core(); the bottom screen stays the debug console.
		citro_ready = C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
		if (citro_ready) {
			C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
			// Default tint mode is Solid: PlainImageTint(color, 1.0) would
			// REPLACE the texel color (observed: textured quads rendered as
			// flat white regardless of texture). TintMult = texel * tint,
			// i.e. Godot's modulate semantics.
			C2D_SetTintMode(C2D_TintMult);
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
			// C3D_RenderTargetClear expects 0xAABBGGRR, i.e. the byte-reverse
			// of C2D_Color32's 0xRRGGBBAA (verified: gray cleared as salmon).
			u32 rgba = RasterizerCanvas3DS::_color_to_c2d(bg);
			u32 abgr = ((rgba & 0xFFu) << 24) | ((rgba & 0xFF00u) << 8) | ((rgba >> 8) & 0xFF00u) | (rgba >> 24);
			C3D_RenderTargetClear(top_screen, C3D_CLEAR_ALL, abgr, 0);
		}
		C2D_SceneBegin(top_screen);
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
