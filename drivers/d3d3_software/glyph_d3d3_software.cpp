#include "graphics_device_d3d3_software.h"

#include "core/hashfuncs.h"

FixedFunctionGraphicsDeviceD3D3Software::D3D3SoftwareGlyph::D3D3SoftwareGlyph() :
		surface(nullptr), texture_id(0), color(0) {}

FixedFunctionGraphicsDeviceD3D3Software::D3D3SoftwareGlyph::~D3D3SoftwareGlyph() {
	release();
}

void FixedFunctionGraphicsDeviceD3D3Software::D3D3SoftwareGlyph::release() {
	if (surface != nullptr) {
		surface->Release();
		surface = nullptr;
	}
	texture_id = 0;
}

Error FixedFunctionGraphicsDeviceD3D3Software::_prepare_binary_glyph_view(D3D3SoftwareTexture &r_texture) {
	D3D3SoftwareTextureView &view = r_texture.binary_glyph;
	if (view.surface != nullptr && view.surface->IsLost() == DD_OK) {
		return OK;
	}
	view.release();
	const Size2i &size = r_texture.upload_size;
	Error error = _create_texture_view(view, size, _alpha_texture_format);
	if (error == OK) {
		DDSURFACEDESC input = {};
		input.dwSize = sizeof(input);
		error = _check_result(r_texture.alpha.surface->Lock(nullptr, &input, DDLOCK_WAIT | DDLOCK_READONLY, nullptr));
		if (error == OK) {
			DDSURFACEDESC output = {};
			output.dwSize = sizeof(output);
			error = _check_result(view.surface->Lock(nullptr, &output, DDLOCK_WAIT, nullptr));
			if (error == OK) {
				for (int y = 0; y < size.y; y++) {
					const uint32_t *const src = reinterpret_cast<const uint32_t *>(static_cast<const uint8_t *>(input.lpSurface) + ptrdiff_t(y) * input.lPitch);
					uint32_t *const dst = reinterpret_cast<uint32_t *>(static_cast<uint8_t *>(output.lpSurface) + ptrdiff_t(y) * output.lPitch);
					for (int x = 0; x < size.x; x++) {
						const uint32_t alpha = (src[x] >> 24) >= GLYPH_ALPHA_THRESHOLD ? 0xff000000 : 0;
						dst[x] = alpha | (src[x] & 0xffffff);
					}
				}
				error = _check_result(view.surface->Unlock(nullptr));
			}
			const Error unlocked = _check_result(r_texture.alpha.surface->Unlock(nullptr));
			if (error == OK) {
				error = unlocked;
			}
		}
	}
	if (error != OK) {
		view.release();
	}
	return error;
}

Error FixedFunctionGraphicsDeviceD3D3Software::_create_keyed_glyph(D3D3SoftwareGlyph &r_glyph, IDirectDrawSurface *p_atlas, const Ref<Image> &p_image, const Rect2i &p_source, const uint32_t p_color) {
	// Reserve a color different from this glyph's ink, including magenta ink.
	const uint32_t key = p_color == 0xff00ff ? 0x00ff00 : 0xff00ff;
	DDSURFACEDESC output = {};
	output.dwSize = sizeof(output);
	output.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT;
	output.dwWidth = p_source.size.x;
	output.dwHeight = p_source.size.y;
	output.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_SYSTEMMEMORY;
	output.ddpfPixelFormat.dwSize = sizeof(DDPIXELFORMAT);
	output.ddpfPixelFormat.dwFlags = DDPF_RGB;
	output.ddpfPixelFormat.dwRGBBitCount = 32;
	output.ddpfPixelFormat.dwRBitMask = 0xff0000;
	output.ddpfPixelFormat.dwGBitMask = 0x00ff00;
	output.ddpfPixelFormat.dwBBitMask = 0x0000ff;
	Error error = _check_result(_ddraw->CreateSurface(&output, &r_glyph.surface, nullptr));
	if (error != OK) {
		return error;
	}
	DDCOLORKEY color_key = { key, key };
	error = _check_result(r_glyph.surface->SetColorKey(DDCKEY_SRCBLT, &color_key));
	if (error != OK) {
		return error;
	}

	DDSURFACEDESC input = {};
	input.dwSize = sizeof(input);
	PoolByteArray pixels;
	PoolByteArray::Read image_read;
	if (p_image.is_valid()) {
		pixels = p_image->get_data();
		image_read = pixels.read();
	} else {
		error = _check_result(p_atlas->Lock(nullptr, &input, DDLOCK_READONLY | DDLOCK_WAIT, nullptr));
	}
	if (error != OK) {
		return error;
	}
	const uint8_t *const source = p_image.is_valid() ? image_read.ptr() : static_cast<const uint8_t *>(input.lpSurface);
	const int pitch = p_image.is_valid() ? p_image->get_width() * 4 : input.lPitch;
	error = _check_result(r_glyph.surface->Lock(nullptr, &output, DDLOCK_WAIT, nullptr));
	if (error == OK) {
		bool monochrome = true;
		for (int y = 0; y < p_source.size.y && monochrome; y++) {
			const uint8_t *const input_row = source + ptrdiff_t(p_source.position.y + y) * pitch;
			const uint32_t *const src = reinterpret_cast<const uint32_t *>(input_row) + p_source.position.x;
			uint8_t *const output_row = static_cast<uint8_t *>(output.lpSurface) + ptrdiff_t(y) * output.lPitch;
			uint32_t *const dst = reinterpret_cast<uint32_t *>(output_row);
			for (int x = 0; x < p_source.size.x; x++) {
				// RGBA8 CPU images and native BGRA8 agree on alpha and pure white.
				if ((src[x] >> 24) < GLYPH_ALPHA_THRESHOLD) {
					dst[x] = key;
				} else if ((src[x] & 0xffffff) == 0xffffff) {
					dst[x] = p_color;
				} else {
					monochrome = false;
					break;
				}
			}
		}
		error = _check_result(r_glyph.surface->Unlock(nullptr));
		if (error == OK && !monochrome) {
			error = ERR_UNAVAILABLE;
		}
	}
	const Error unlocked = p_image.is_valid() ? OK : _check_result(p_atlas->Unlock(nullptr));
	return unlocked == OK ? error : unlocked;
}

Error FixedFunctionGraphicsDeviceD3D3Software::blit_canvas_glyph(const RID p_texture, const Rect2 &p_uv, const Rect2 &p_bounds, const uint32_t p_color, const FFDrawParameters &p_state) {
	if (!p_state.texture_rgb_enabled || !p_state.texture_alpha_enabled ||
			(p_state.blend_mode != BLEND_MODE_MIX && (p_state.blend_mode != BLEND_MODE_DISABLED || _capabilities.blend_mix)) || ((p_color >> 24) != 255 && _capabilities.blend_mix)) {
		return ERR_UNAVAILABLE;
	}
	const Error error = _check_canvas_blt(p_state);
	if (error != OK) {
		return error;
	}
	if (!_pass->rgb888_fill || !_texture_owner.owns(p_texture)) {
		return ERR_UNAVAILABLE;
	}
	if ((p_color >> 24) == 0) {
		return OK;
	}
	// Without native alpha, draw nonzero text opacity as opaque ink rather than
	// falling back to an opaque, downscaled atlas. Keep binary glyph coverage.
	D3D3SoftwareTexture *const texture = _texture_owner.getptr(p_texture);
	if (texture->glyph_image.is_null() && (texture->upload_size != texture->size || texture->alpha.surface == nullptr)) {
		return ERR_UNAVAILABLE;
	}
	if (texture->glyph_image.is_valid() && texture->glyph_image->get_format() != Image::FORMAT_RGBA8) {
		Ref<Image> rgba;
		const Error converted = prepare_rgba8_upload(texture->glyph_image, rgba);
		if (converted != OK) {
			return converted;
		}
		texture->glyph_image = rgba;
	}
	const Vector2 size = texture->size;
	const Rect2 source(p_uv.position * size, p_uv.size * size);
	const Point2 end = source.position + source.size;
	const Rect2 dest = _get_native_canvas_bounds(p_bounds);
	if (source.position.x < 0 || source.position.y < 0 || end.x > size.x || end.y > size.y ||
			source.size.x <= 0 || source.size.y <= 0 || source.size.x > real_t(MAX_GLYPH_SIZE) || source.size.y > real_t(MAX_GLYPH_SIZE) ||
			source.position != source.position.floor() || source.size != source.size.floor() ||
			dest.position != dest.position.floor() || dest.size != source.size) {
		return ERR_UNAVAILABLE;
	}
	RECT dst;
	if (!_get_clipped_blt_rect(dest, _get_native_draw_viewport(p_state), dst)) {
		return ERR_UNAVAILABLE;
	}
	if (dst.left == dst.right || dst.top == dst.bottom) {
		return OK;
	}
	if (_glyph_cache == nullptr) {
		_glyph_cache = memnew_arr(D3D3SoftwareGlyph, GLYPH_CACHE_SIZE);
		if (_glyph_cache == nullptr) {
			return ERR_UNAVAILABLE;
		}
	}
	const uint32_t color = p_color & 0xffffff;
	const uint32_t texture_id = p_texture.get_id();
	const Rect2i region = source;
	uint32_t hash = hash_djb2_one_32(texture_id);
	hash = hash_djb2_one_32(region.position.x, hash);
	hash = hash_djb2_one_32(region.position.y, hash);
	hash = hash_djb2_one_32(region.size.x, hash);
	hash = hash_djb2_one_32(region.size.y, hash);
	hash = hash_djb2_one_32(color, hash);
	D3D3SoftwareGlyph &glyph = _glyph_cache[hash_djb2_one_32(hash >> 16, hash) % GLYPH_CACHE_SIZE];
	if (glyph.texture_id != texture_id || glyph.source != region || glyph.color != color ||
			(glyph.surface != nullptr && glyph.surface->IsLost() != DD_OK)) {
		D3D3SoftwareGlyph replacement;
		const Error created = _create_keyed_glyph(replacement, texture->alpha.surface, texture->glyph_image, region, color);
		if (created != OK && created != ERR_UNAVAILABLE) {
			return ERR_UNAVAILABLE;
		}
		if (created == ERR_UNAVAILABLE) {
			// Remember glyphs that need the ordinary path, such as colored bitmap glyphs.
			replacement.release();
		}
		SWAP(glyph.surface, replacement.surface);
		glyph.texture_id = texture_id;
		glyph.source = region;
		glyph.color = color;
	}
	if (glyph.surface == nullptr) {
		return ERR_UNAVAILABLE;
	}
	const LONG x = LONG(dest.position.x);
	const LONG y = LONG(dest.position.y);
	RECT src = { dst.left - x, dst.top - y, dst.right - x, dst.bottom - y };
	const Error blit = _check_result(_pass->color->Blt(&dst, glyph.surface, &src, DDBLT_KEYSRC | DDBLT_WAIT, nullptr));
	return blit == OK || blit == ERR_SKIP ? blit : ERR_UNAVAILABLE;
}
