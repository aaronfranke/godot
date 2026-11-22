#include "graphics_device_d3d3_software.h"

#include <string.h>

FixedFunctionGraphicsDeviceD3D3Software::D3D3SoftwareTextureView::D3D3SoftwareTextureView() :
		surface(nullptr),
		texture(nullptr),
		device_id(0),
		handle(0) {}

FixedFunctionGraphicsDeviceD3D3Software::D3D3SoftwareTextureView::~D3D3SoftwareTextureView() {
	release();
}

void FixedFunctionGraphicsDeviceD3D3Software::D3D3SoftwareTextureView::release() {
	if (texture != nullptr) {
		texture->Release();
		texture = nullptr;
	}
	if (surface != nullptr) {
		surface->Release();
		surface = nullptr;
	}
	handle = 0;
	device_id = 0;
}

FixedFunctionGraphicsDeviceD3D3Software::D3D3SoftwareTexture::D3D3SoftwareTexture() :
		target(nullptr),
		keyed_sprite(nullptr),
		uv_scale(1, 1),
		bytes(0),
		sprite_blit_eligible(false) {}

FixedFunctionGraphicsDeviceD3D3Software::D3D3SoftwareTexture::~D3D3SoftwareTexture() {
	if (keyed_sprite != nullptr) {
		keyed_sprite->Release();
	}
	if (target != nullptr) {
		// Release the texture interface before the device and its color surface.
		opaque.release();
		memdelete(target);
	}
}

uint64_t FixedFunctionGraphicsDeviceD3D3Software::D3D3SoftwareTexture::get_bytes() const {
	const uint64_t rgba_bytes = uint64_t(upload_size.x) * upload_size.y * 4;
	return bytes + (binary_glyph.surface ? rgba_bytes : 0) + (keyed_sprite ? rgba_bytes : 0);
}

HRESULT CALLBACK FixedFunctionGraphicsDeviceD3D3Software::_select_texture_format(DDSURFACEDESC *const p_surface, void *const p_context) {
	const DDPIXELFORMAT &candidate = p_surface->ddpfPixelFormat;
	FixedFunctionGraphicsDeviceD3D3Software *const device = static_cast<FixedFunctionGraphicsDeviceD3D3Software *>(p_context);
	const bool rgb888 = candidate.dwRGBBitCount == 32 && candidate.dwRBitMask == 0xff0000 && candidate.dwGBitMask == 0xff00 && candidate.dwBBitMask == 0xff;
	if (candidate.dwFlags == (DDPF_RGB | DDPF_ALPHAPIXELS) && rgb888 && candidate.dwRGBAlphaBitMask == 0xff000000) {
		device->_alpha_texture_format = candidate;
	}
	if (candidate.dwFlags != DDPF_RGB) {
		return D3DENUMRET_OK;
	}
	DDPIXELFORMAT &chosen = device->_texture_format;
	if (rgb888) {
		chosen = candidate;
		return D3DENUMRET_OK;
	}
	if (chosen.dwRGBBitCount != 32 && candidate.dwRGBBitCount == 16 && candidate.dwBBitMask == 0x1f &&
			((candidate.dwRBitMask == 0xf800 && candidate.dwGBitMask == 0x7e0) || (candidate.dwRBitMask == 0x7c00 && candidate.dwGBitMask == 0x3e0 && !chosen.dwSize))) {
		chosen = candidate;
	}
	return D3DENUMRET_OK;
}

Error FixedFunctionGraphicsDeviceD3D3Software::_create_texture_view(D3D3SoftwareTextureView &r_view, const Size2i &p_size, const DDPIXELFORMAT &p_format) {
	DDSURFACEDESC description = {};
	description.dwSize = sizeof(description);
	description.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT;
	description.dwWidth = p_size.x;
	description.dwHeight = p_size.y;
	description.ddsCaps.dwCaps = DDSCAPS_TEXTURE | DDSCAPS_SYSTEMMEMORY;
	description.ddpfPixelFormat = p_format;
	HRESULT result = _ddraw->CreateSurface(&description, &r_view.surface, nullptr);
	if (SUCCEEDED(result)) {
		result = r_view.surface->QueryInterface(IID_IDirect3DTexture, reinterpret_cast<void **>(&r_view.texture));
	}
	return _check_result(result);
}

Error FixedFunctionGraphicsDeviceD3D3Software::_upload_texture_view(D3D3SoftwareTextureView &r_view, const Size2i &p_size, const DDPIXELFORMAT &p_format, const uint8_t *const p_rgba, const bool p_use_alpha) {
	const Error created = _create_texture_view(r_view, p_size, p_format);
	if (created != OK) {
		return created;
	}
	DDSURFACEDESC description = {};
	description.dwSize = sizeof(description);
	const Error locked = _check_result(r_view.surface->Lock(nullptr, &description, DDLOCK_WAIT, nullptr));
	if (locked != OK) {
		return locked;
	}
	const bool rgb565 = p_format.dwGBitMask == 0x7e0;
	for (int y = 0; y < p_size.y; y++) {
		const uint8_t *src = p_rgba + size_t(y) * p_size.x * 4;
		uint8_t *const row = static_cast<uint8_t *>(description.lpSurface) + ptrdiff_t(y) * description.lPitch;
		if (p_format.dwRGBBitCount == 32) {
			uint32_t *const dest = reinterpret_cast<uint32_t *>(row);
			for (int x = 0; x < p_size.x; x++, src += 4) {
				const uint32_t alpha = p_use_alpha ? uint32_t(src[3]) << 24 : 0xff000000;
				dest[x] = (alpha & p_format.dwRGBAlphaBitMask) | (uint32_t(src[0]) << 16) | (uint32_t(src[1]) << 8) | src[2];
			}
		} else {
			uint16_t *const dest = reinterpret_cast<uint16_t *>(row);
			for (int x = 0; x < p_size.x; x++, src += 4) {
				const uint16_t red = src[0] >> 3;
				const uint16_t green = src[1] >> (rgb565 ? 2 : 3);
				dest[x] = (red << (rgb565 ? 11 : 10)) | (green << 5) | (src[2] >> 3);
			}
		}
	}
	return _check_result(r_view.surface->Unlock(nullptr));
}

uint32_t FixedFunctionGraphicsDeviceD3D3Software::_probe_texture_extent(const bool p_horizontal, const DDPIXELFORMAT &p_format) {
	// Probe narrow surfaces rather than allocating a full 4096 × 4096 atlas at startup.
	enum { PROBE_SIZE = 8 };
	if (_pass->native_size.x < PROBE_SIZE || _pass->native_size.y < PROBE_SIZE) {
		return 256;
	}
	for (int extent = 4096; extent > 256; extent /= 2) {
		D3D3SoftwareTextureView view;
		const Size2i size = p_horizontal ? Size2i(extent, PROBE_SIZE) : Size2i(PROBE_SIZE, extent);
		PoolByteArray pixels;
		if (pixels.resize(size.x * size.y * 4) != OK) {
			return 256;
		}
		{
			const PoolByteArray::Write write = pixels.write();
			for (int y = 0; y < size.y; y++) {
				for (int x = 0; x < size.x; x++) {
					uint8_t *const pixel = write.ptr() + (y * size.x + x) * 4;
					const bool second_half = p_horizontal ? x >= size.x / 2 : y >= size.y / 2;
					pixel[0] = second_half ? 0 : 255;
					pixel[1] = second_half ? 255 : 0;
					pixel[2] = 0;
					pixel[3] = 255;
				}
			}
		}
		const PoolByteArray::Read read = pixels.read();
		if (_upload_texture_view(view, size, p_format, read.ptr()) != OK ||
				FAILED(view.texture->GetHandle(_pass->device, &view.handle)) || !view.handle ||
				_set_viewport(Rect2i(0, 0, PROBE_SIZE, PROBE_SIZE)) != OK) {
			continue;
		}
		// Some legacy RGB runtimes accept a handle for an extent they cannot sample.
		// Test both halves so a wrapped or truncated texture cannot raise our limits.
		D3DMATRIX identity = {};
		identity._11 = identity._22 = identity._33 = identity._44 = 1;
		_pass->projection_valid = false;
		if (FAILED(_pass->device->SetMatrix(_pass->projection_matrix, &identity)) || FAILED(_pass->device->BeginScene())) {
			continue;
		}
		const FixedFunctionVertex vertices[] = {
			{ -1, 1, 0.5f, 0xffffffff, 0, 0 },
			{ 1, 1, 0.5f, 0xffffffff, 1, 0 },
			{ 1, -1, 0.5f, 0xffffffff, 1, 1 },
			{ -1, 1, 0.5f, 0xffffffff, 0, 0 },
			{ 1, -1, 0.5f, 0xffffffff, 1, 1 },
			{ -1, -1, 0.5f, 0xffffffff, 0, 1 },
		};
		D3DRECT area = {};
		area.x2 = area.y2 = PROBE_SIZE;
		const bool drawn = SUCCEEDED(_pass->viewport->Clear(1, &area, D3DCLEAR_TARGET)) &&
				_draw_batch(vertices, 6, view.handle, FFDrawParameters(), Vector2(1, 1)) == OK;
		if (FAILED(_pass->device->EndScene()) || !drawn) {
			continue;
		}
		DDSURFACEDESC desc = {};
		desc.dwSize = sizeof(desc);
		if (FAILED(_pass->color->Lock(nullptr, &desc, DDLOCK_WAIT | DDLOCK_READONLY, nullptr))) {
			continue;
		}
		const DDPIXELFORMAT &format = desc.ddpfPixelFormat;
		const uint32_t bytes = format.dwRGBBitCount / 8;
		uint32_t colors[2] = {};
		const bool rgb = (format.dwFlags & DDPF_RGB) && bytes >= 2 && bytes <= 4 && format.dwRBitMask && format.dwGBitMask;
		if (rgb) {
			for (int half = 0; half < 2; half++) {
				const int varying = half ? PROBE_SIZE * 3 / 4 : PROBE_SIZE / 4;
				const int x = p_horizontal ? varying : PROBE_SIZE / 2;
				const int y = p_horizontal ? PROBE_SIZE / 2 : varying;
				const uint8_t *const row = static_cast<const uint8_t *>(desc.lpSurface) + y * desc.lPitch;
				memcpy(&colors[half], row + x * bytes, bytes);
			}
		}
		if (SUCCEEDED(_pass->color->Unlock(nullptr)) && rgb &&
				_unpack_channel(colors[0], format.dwRBitMask) >= 240 && _unpack_channel(colors[0], format.dwGBitMask) <= 8 &&
				_unpack_channel(colors[1], format.dwRBitMask) <= 8 && _unpack_channel(colors[1], format.dwGBitMask) >= 240) {
			return extent;
		}
	}
	return 256;
}

Error FixedFunctionGraphicsDeviceD3D3Software::texture_create(const Ref<Image> &p_image, RID &r_texture, const bool p_allow_during_frame) {
	Error error = _check_thread();
	if (error != OK || (_frame_active && !p_allow_during_frame)) {
		return error == OK ? ERR_BUSY : error;
	}
	Ref<Image> upload;
	error = prepare_texture_upload(p_image, upload);
	if (error != OK) {
		return error;
	}
	const Size2i source_size(p_image->get_width(), p_image->get_height());
	const Size2i upload_size(upload->get_width(), upload->get_height());
	const Image::AlphaMode alpha = _capabilities.blend_mix ? upload->detect_alpha() : Image::ALPHA_NONE;
	const PoolVector<uint8_t> bytes = upload->get_data();
	const PoolVector<uint8_t>::Read source = bytes.read();
	D3D3SoftwareTexture *texture = memnew(D3D3SoftwareTexture);
	texture->size = source_size;
	texture->upload_size = upload_size;
	texture->sprite_blit_eligible = alpha == Image::ALPHA_BIT && source_size == upload_size && uint64_t(upload_size.x) * upload_size.y <= MAX_KEYED_SPRITE_PIXELS;
	const DDPIXELFORMAT &opaque_format = _capabilities.blend_mix ? _alpha_texture_format : _texture_format;
	texture->bytes = upload_size.x * upload_size.y * (opaque_format.dwRGBBitCount / 8);
	error = _upload_texture_view(texture->opaque, upload_size, opaque_format, source.ptr(), false);
	if (error == OK && alpha != Image::ALPHA_NONE) {
		error = _upload_texture_view(texture->alpha, upload_size, _alpha_texture_format, source.ptr());
		texture->bytes += upload_size.x * upload_size.y * (_alpha_texture_format.dwRGBBitCount / 8);
	}
	if (error == OK && !_capabilities.blend_mix) {
		// NT4's RGB device cannot sample alpha textures. DirectDraw's keyed glyph
		// cache can still use the original coverage, without native texture limits.
		texture->glyph_image = p_image;
	}
	if (error != OK) {
		memdelete(texture);
		return error;
	}
	texture->rid = _texture_owner.make_rid(texture);
	_textures.push_back(texture);
	r_texture = texture->rid;
	return OK;
}

Error FixedFunctionGraphicsDeviceD3D3Software::texture_create_render_target(const uint32_t p_width, const uint32_t p_height, RID &r_texture, const bool p_transparent) {
	Error error = _check_thread();
	if (error != OK || _frame_active) {
		return error == OK ? ERR_BUSY : error;
	}
	if (!p_width || !p_height) {
		return ERR_INVALID_PARAMETER;
	}
	if (p_transparent || !_capabilities.render_target_opaque || p_width > INT32_MAX || p_height > INT32_MAX) {
		return ERR_UNAVAILABLE;
	}
	Size2i limit(MIN(uint32_t(MAX_RENDER_TARGET_LIMIT), _capabilities.max_texture_width), MIN(uint32_t(MAX_RENDER_TARGET_LIMIT), _capabilities.max_texture_height));
	if (_capabilities.texture_square_only) {
		limit.x = limit.y = MIN(limit.x, limit.y);
	}
	const Size2i size(p_width, p_height);
	const Size2i native_size = _fit_render_size(size, limit);
	Size2i backing_size(next_power_of_2(native_size.x), next_power_of_2(native_size.y));
	if (_capabilities.texture_square_only) {
		backing_size.x = backing_size.y = MAX(backing_size.x, backing_size.y);
	}
	if (FixedFunctionGraphicsDevice::validate_texture_size(backing_size.x, backing_size.y) != OK) {
		return ERR_UNAVAILABLE;
	}
	D3D3SoftwareTexture *const texture = memnew(D3D3SoftwareTexture);
	texture->size = size;
	texture->uv_scale = Vector2(native_size) / Vector2(backing_size);
	texture->target = memnew(D3D3SoftwareRenderTarget);
	texture->target->size = size;
	texture->target->native_size = native_size;
	DDSURFACEDESC description = {};
	description.dwSize = sizeof(description);
	description.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT;
	description.dwWidth = backing_size.x;
	description.dwHeight = backing_size.y;
	description.ddsCaps.dwCaps = DDSCAPS_TEXTURE | DDSCAPS_3DDEVICE | DDSCAPS_SYSTEMMEMORY;
	description.ddpfPixelFormat = _texture_format;
	error = _check_result(_ddraw->CreateSurface(&description, &texture->target->color, nullptr));
	if (error == OK) {
		error = _create_pass(*texture->target, backing_size);
	}
	if (error == OK) {
		error = _check_result(texture->target->color->QueryInterface(IID_IDirect3DTexture, reinterpret_cast<void **>(&texture->opaque.texture)));
	}
	if (error != OK) {
		memdelete(texture);
		return error == FAILED ? ERR_UNAVAILABLE : error;
	}
	texture->bytes = backing_size.x * backing_size.y * (_texture_format.dwRGBBitCount / 8 + 2);
	texture->rid = _texture_owner.make_rid(texture);
	_textures.push_back(texture);
	r_texture = texture->rid;
	return OK;
}

bool FixedFunctionGraphicsDeviceD3D3Software::texture_is_render_target_ready(const RID p_texture) const {
	if (!_texture_owner.owns(p_texture)) {
		return false;
	}
	const D3D3SoftwareRenderTarget *const target = _texture_owner.getptr(p_texture)->target;
	return target && target->readable && !target->is_lost();
}

Error FixedFunctionGraphicsDeviceD3D3Software::texture_get_info(const RID p_texture, FFTextureInfo &r_info) const {
	if (!_texture_owner.owns(p_texture)) {
		return ERR_INVALID_PARAMETER;
	}
	const D3D3SoftwareTexture *const texture = _texture_owner.getptr(p_texture);
	r_info.size = texture->size;
	r_info.bytes = texture->get_bytes();
	return OK;
}

uint64_t FixedFunctionGraphicsDeviceD3D3Software::get_texture_memory_usage() const {
	uint64_t bytes = 0;
	for (const List<D3D3SoftwareTexture *>::Element *entry = _textures.front(); entry; entry = entry->next()) {
		bytes += entry->get()->get_bytes();
	}
	if (_glyph_cache != nullptr) {
		for (int i = 0; i < GLYPH_CACHE_SIZE; i++) {
			const D3D3SoftwareGlyph &glyph = _glyph_cache[i];
			if (glyph.surface != nullptr) {
				bytes += uint64_t(glyph.source.size.x) * glyph.source.size.y * 4;
			}
		}
	}
	return bytes;
}

Error FixedFunctionGraphicsDeviceD3D3Software::texture_free(const RID p_texture) {
	const Error error = _check_thread();
	if (error != OK || _frame_active) {
		return error == OK ? ERR_BUSY : error;
	}
	if (!_texture_owner.owns(p_texture)) {
		return ERR_INVALID_PARAMETER;
	}
	if (_glyph_cache != nullptr) {
		for (int i = 0; i < GLYPH_CACHE_SIZE; i++) {
			if (_glyph_cache[i].texture_id == p_texture.get_id()) {
				_glyph_cache[i].release();
			}
		}
	}
	D3D3SoftwareTexture *const texture = _texture_owner.getptr(p_texture);
	_textures.erase(texture);
	_texture_owner.free(p_texture);
	memdelete(texture);
	return OK;
}

uint32_t FixedFunctionGraphicsDeviceD3D3Software::_unpack_channel(const uint32_t p_pixel, const uint32_t p_mask) {
	return uint32_t((uint64_t(p_pixel & p_mask) * 255 + p_mask / 2) / p_mask);
}

Error FixedFunctionGraphicsDeviceD3D3Software::read_frame(uint32_t *const p_pixels, const size_t p_pixel_count) {
	const Error error = _check_thread();
	if (error != OK || _frame_active || (!_window_target.readable && !_window_target.presented) || _window_target.is_lost()) {
		return error == OK ? ERR_UNCONFIGURED : error;
	}
	const Size2i size = _window_target.size;
	if (p_pixels == nullptr || p_pixel_count < uint64_t(size.x) * size.y) {
		return ERR_INVALID_PARAMETER;
	}
	return _read_surface(_window_target, p_pixels);
}
