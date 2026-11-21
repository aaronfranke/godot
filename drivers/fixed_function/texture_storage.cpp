#include "texture_storage.h"

#include "core/math/math_funcs.h"

FixedFunctionTextureStorage::FFCanvasTexture::FFCanvasTexture() :
		base_color(1, 1, 1), shininess(1), filter(RSE::CANVAS_ITEM_TEXTURE_FILTER_DEFAULT), repeat(RSE::CANVAS_ITEM_TEXTURE_REPEAT_DEFAULT) {}

Error FixedFunctionTextureStorage::canvas_texture_set_shading_parameters(const RID p_texture, const Color &p_base_color, const float p_shininess) {
	FFCanvasTexture *const texture = _canvas_texture_owner.get_or_null(p_texture);
	if (!texture || _clearing || !Math::is_finite(p_shininess)) {
		return ERR_INVALID_PARAMETER;
	}
	for (int i = 0; i < 4; i++) {
		if (!Math::is_finite(p_base_color[i])) {
			return ERR_INVALID_PARAMETER;
		}
	}
	// Retain the request; these values have no effect without the unavailable lighting pass.
	texture->base_color = p_base_color;
	texture->shininess = p_shininess;
	return OK;
}

RID FixedFunctionTextureStorage::canvas_texture_create() {
	if (_clearing) {
		return RID();
	}
	FFCanvasTexture *const texture = memnew(FFCanvasTexture);
	_canvas_textures.push_back(texture);
	return _canvas_texture_owner.make_rid(texture);
}

Error FixedFunctionTextureStorage::canvas_texture_free(const RID p_texture) {
	FFCanvasTexture *const texture = _canvas_texture_owner.get_or_null(p_texture);
	if (!texture) {
		return ERR_INVALID_PARAMETER;
	}
	_canvas_texture_owner.free(p_texture);
	_canvas_textures.erase(texture);
	memdelete(texture);
	return OK;
}

Error FixedFunctionTextureStorage::canvas_texture_set_channel(const RID p_texture, RSE::CanvasTextureChannel p_channel, const RID p_source) {
	FFCanvasTexture *const texture = _canvas_texture_owner.get_or_null(p_texture);
	if (!texture || p_channel < 0 || p_channel > RSE::CANVAS_TEXTURE_CHANNEL_SPECULAR || (p_source.is_valid() && !texture_can_be_referenced(p_source))) {
		return ERR_INVALID_PARAMETER;
	}
	switch (p_channel) {
		case RSE::CANVAS_TEXTURE_CHANNEL_DIFFUSE:
			texture->diffuse = p_source;
			break;
		case RSE::CANVAS_TEXTURE_CHANNEL_NORMAL:
			texture->normal = p_source;
			break;
		case RSE::CANVAS_TEXTURE_CHANNEL_SPECULAR:
			texture->specular = p_source;
			break;
		default:
			return ERR_INVALID_PARAMETER;
	}
	return OK;
}

Error FixedFunctionTextureStorage::canvas_texture_set_filter(const RID p_texture, RSE::CanvasItemTextureFilter p_filter) {
	FFCanvasTexture *const texture = _canvas_texture_owner.get_or_null(p_texture);
	if (!texture || p_filter < 0 || p_filter >= RSE::CANVAS_ITEM_TEXTURE_FILTER_MAX) {
		return ERR_INVALID_PARAMETER;
	}
	texture->filter = p_filter;
	return OK;
}

Error FixedFunctionTextureStorage::canvas_texture_set_repeat(const RID p_texture, RSE::CanvasItemTextureRepeat p_repeat) {
	FFCanvasTexture *const texture = _canvas_texture_owner.get_or_null(p_texture);
	if (!texture || p_repeat < 0 || p_repeat >= RSE::CANVAS_ITEM_TEXTURE_REPEAT_MAX) {
		return ERR_INVALID_PARAMETER;
	}
	texture->repeat = p_repeat;
	return OK;
}

Error FixedFunctionTextureStorage::canvas_texture_resolve(RID &r_texture, RSE::CanvasItemTextureFilter &r_filter, RSE::CanvasItemTextureRepeat &r_repeat) const {
	if (!_canvas_texture_owner.owns(r_texture)) {
		return !r_texture.is_valid() || texture_can_be_referenced(r_texture) ? OK : ERR_INVALID_PARAMETER;
	}
	const FFCanvasTexture *const texture = _canvas_texture_owner.get_or_null(r_texture);
	// Normal and specular channels are only needed by the optional lighting pass.
	if (texture->filter != RSE::CANVAS_ITEM_TEXTURE_FILTER_DEFAULT) {
		r_filter = texture->filter;
	}
	if (texture->repeat != RSE::CANVAS_ITEM_TEXTURE_REPEAT_DEFAULT) {
		r_repeat = texture->repeat;
	}
	r_texture = texture->diffuse;
	return !r_texture.is_valid() || texture_can_be_referenced(r_texture) ? OK : ERR_INVALID_PARAMETER;
}

Error FixedFunctionTextureStorage::texture_replace(const RID p_texture, const RID p_replacement) {
	FFTexture *const texture = _get_texture(p_texture);
	FFTexture *const replacement = _get_texture(p_replacement);
	if (_clearing || !texture || !replacement || texture == replacement) {
		return ERR_INVALID_PARAMETER;
	}
	if (_updating || texture->free_pending || replacement->free_pending || texture->render_target || replacement->render_target || texture->proxy || replacement->proxy) {
		return ERR_ALREADY_IN_USE;
	}
	if (replacement->image.is_null()) {
		return ERR_UNCONFIGURED;
	}
	_invalidate_msdf(texture);
	_invalidate_msdf(replacement);
	// Preserve the destination identity and wrappers; retire old native backing while idle.
	if (texture->device_texture.is_valid()) {
		_retired_device_textures.push_back(texture->device_texture);
	}
	_cancel_upload(texture);
	texture->device_texture = replacement->device_texture;
	replacement->device_texture = RID();
	texture->cpu_image_bake_after = texture->cpu_image_version ? _frame_number + 2 : replacement->cpu_image_bake_after;
	texture->image = replacement->image;
	texture->cpu_image_version = replacement->cpu_image_version;
	_discard_cpu_sample(texture);
	texture->cpu_sample_rgba = replacement->cpu_sample_rgba;
	if (!texture->cpu_sample_rgba.is_empty()) {
		texture->cpu_sample_frame = replacement->cpu_sample_frame;
		_cpu_sample_textures.insert(texture);
	}
	texture->panorama_average_rgba = replacement->panorama_average_rgba;
	texture->panorama_sky_rgba = replacement->panorama_sky_rgba;
	texture->panorama_ground_rgba = replacement->panorama_ground_rgba;
	texture->size = replacement->size;
	texture->image_size = replacement->image_size;
	texture->format = replacement->format;
	texture->allocated = replacement->allocated;
	texture->size_overridden = replacement->size_overridden;
	texture->upload_failed = replacement->upload_failed;
	texture->flags = replacement->flags;
	texture->sampler_flags = replacement->sampler_flags;
	// Preserve the destination's upload policy when adopting a CPU-only image.
	if (replacement->upload_pending || (!texture->upload_on_use && !texture->device_texture.is_valid() && !texture->upload_failed)) {
		_queue_upload(texture);
		if (texture->upload_pending) {
			texture->pending_decoded_image = replacement->pending_decoded_image;
		}
	}
	while (replacement->proxy_owners.front()) {
		FFTexture *const owner = replacement->proxy_owners.front()->get();
		replacement->proxy_owners.erase(owner);
		owner->proxy = texture;
		texture->proxy_owners.insert(owner);
	}
	_free_texture(replacement);
	return OK;
}

FixedFunctionTextureStorage::FFTextureUsage::FFTextureUsage() :
		cpu_bytes(0), native_bytes(0), format(Image::FORMAT_RGBA8) {}
FixedFunctionTextureStorage::FFTextureDetectionData::FFTextureDetectionData() :
		callback(nullptr), userdata(nullptr) {}

Error FixedFunctionTextureStorage::texture_set_detect_callback(const RID p_texture, const FFTextureDetection p_detection, const FFTextureDetectCallback p_callback, void *const p_userdata) {
	if (_clearing) {
		return ERR_UNCONFIGURED;
	}
	FFTexture *const texture = _get_texture(p_texture);
	if (!texture || p_detection >= DETECT_MAX || p_detection == DETECT_ROUGHNESS) {
		return ERR_INVALID_PARAMETER;
	}
	if (texture->free_pending) {
		return ERR_ALREADY_IN_USE;
	}
	texture->detection[p_detection].callback = p_callback;
	texture->detection[p_detection].userdata = p_callback ? p_userdata : nullptr;
	return OK;
}

Error FixedFunctionTextureStorage::texture_get_detect_callback(const RID p_texture, const FFTextureDetection p_detection, FFTextureDetectCallback &r_callback, void *&r_userdata) const {
	const FFTexture *const texture = _get_texture(p_texture);
	if (!texture || p_detection >= DETECT_MAX || p_detection == DETECT_ROUGHNESS) {
		return ERR_INVALID_PARAMETER;
	}
	if (texture->free_pending) {
		return ERR_ALREADY_IN_USE;
	}
	r_callback = texture->detection[p_detection].callback;
	r_userdata = texture->detection[p_detection].userdata;
	return OK;
}

Error FixedFunctionTextureStorage::texture_set_detect_roughness_callback(const RID p_texture, const FFTextureDetectRoughnessCallback p_callback, void *const p_userdata) {
	FFTexture *const texture = _get_texture(p_texture);
	if (_clearing || !texture) {
		return ERR_INVALID_PARAMETER;
	}
	if (texture->free_pending) {
		return ERR_ALREADY_IN_USE;
	}
	texture->detection[DETECT_ROUGHNESS].roughness_callback = p_callback;
	texture->detection[DETECT_ROUGHNESS].userdata = p_callback ? p_userdata : nullptr;
	return OK;
}

Error FixedFunctionTextureStorage::texture_get_detect_roughness_callback(const RID p_texture, FFTextureDetectRoughnessCallback &r_callback, void *&r_userdata) const {
	const FFTexture *const texture = _get_texture(p_texture);
	if (!texture) {
		return ERR_INVALID_PARAMETER;
	}
	if (texture->free_pending) {
		return ERR_ALREADY_IN_USE;
	}
	r_callback = texture->detection[DETECT_ROUGHNESS].roughness_callback;
	r_userdata = texture->detection[DETECT_ROUGHNESS].userdata;
	return OK;
}

Error FixedFunctionTextureStorage::texture_debug_usage(List<FFTextureUsage> *r_info) const {
	if (!r_info) {
		return ERR_INVALID_PARAMETER;
	}
	List<FFTextureUsage> usage;
	for (const List<FFTexture *>::Element *E = _textures.front(); E; E = E->next()) {
		const FFTexture *const texture = E->get();
		if (texture->free_pending) {
			continue;
		}
		FFTextureUsage info;
		info.texture = texture->self;
		info.path = texture->path;
		info.size = texture->image_size;
		info.format = texture->format;
		info.cpu_bytes = texture->image.is_valid() ? texture->image->get_data().size() : 0;
		if (texture->pending_decoded_image.is_valid()) {
			info.cpu_bytes += texture->pending_decoded_image->get_data().size();
		}
		info.cpu_bytes += texture->cpu_sample_rgba.size();
		if (texture->device_texture.is_valid()) {
			FixedFunctionGraphicsDevice::FFTextureInfo native;
			const Error error = _device.texture_get_info(texture->device_texture, native);
			if (error != OK && error != ERR_UNAVAILABLE) {
				return error;
			}
			if (error == OK) {
				info.size = native.size;
				info.native_bytes = native.bytes;
			}
		}
		const FFMSDFCoverage *const coverage = _msdf_textures.getptr(texture);
		if (coverage) {
			for (const RID &mask : coverage->textures) {
				FixedFunctionGraphicsDevice::FFTextureInfo native;
				if (mask.is_valid() && _device.texture_get_info(mask, native) == OK) {
					info.native_bytes += native.bytes;
				}
			}
		}
		usage.push_back(info);
	}
	for (const List<FFTextureUsage>::Element *E = usage.front(); E; E = E->next()) {
		r_info->push_back(E->get());
	}
	return OK;
}

FixedFunctionTextureStorage::FFUpdateScope::FFUpdateScope(bool &p_updating) :
		_updating(p_updating) {
	_updating = true;
}

FixedFunctionTextureStorage::FFUpdateScope::~FFUpdateScope() {
	_updating = false;
}

FixedFunctionTextureStorage::FFTexture::FFTexture() :
		proxy(nullptr),
		render_target(nullptr),
		flags(0),
		format(Image::FORMAT_L8),
		sampler_flags(0),
		allocated(false),
		size_overridden(false),
		upload_on_use(false),
		upload_pending(false),
		upload_failed(false),
		free_pending(false),
		redraw_if_visible(false) {
	detection[DETECT_ROUGHNESS].roughness_callback = nullptr;
}

FixedFunctionTextureStorage::FFRenderTarget::FFRenderTarget() :
		flags(0),
		used(false),
		redraw_on_loss(false),
		clear_requested(false) {
}

FixedFunctionTextureStorage::FFTexture *FixedFunctionTextureStorage::_get_texture(const RID p_texture) const {
	return _texture_owner.owns(p_texture) ? _texture_owner.get_or_null(p_texture) : nullptr;
}

FixedFunctionTextureStorage::FFRenderTarget *FixedFunctionTextureStorage::_get_render_target(const RID p_render_target) const {
	return _render_target_owner.owns(p_render_target) ? _render_target_owner.get_or_null(p_render_target) : nullptr;
}

Error FixedFunctionTextureStorage::_validate_render_target_change(const RID p_render_target) const {
	if (_clearing) {
		return ERR_UNCONFIGURED;
	}
	const FFRenderTarget *const target = _get_render_target(p_render_target);
	if (!target) {
		return ERR_INVALID_PARAMETER;
	}
	return _get_texture(target->texture)->free_pending ? ERR_ALREADY_IN_USE : OK;
}

RID FixedFunctionTextureStorage::texture_create(const bool p_upload_on_use) {
	if (_clearing) {
		return RID();
	}
	FFTexture *const texture = memnew(FFTexture);
	texture->upload_on_use = p_upload_on_use;
	texture->self = _texture_owner.make_rid(texture);
	_textures.push_back(texture);
	return texture->self;
}

bool FixedFunctionTextureStorage::texture_can_be_referenced(const RID p_texture) const {
	const FFTexture *const texture = _get_texture(p_texture);
	return !_clearing && texture && !texture->free_pending;
}

Error FixedFunctionTextureStorage::_validate_allocation(const FFTexture *const p_texture, const Size2i &p_size, const Image::Format p_format, const uint8_t p_sampler_flags) const {
	if (_clearing) {
		return ERR_UNCONFIGURED;
	}
	if (!p_texture || p_size.x <= 0 || p_size.y <= 0 || p_size.x > Image::MAX_WIDTH || p_size.y > Image::MAX_HEIGHT ||
			p_format < Image::FORMAT_L8 || p_format >= Image::FORMAT_MAX || (p_sampler_flags & ~FixedFunctionGraphicsDevice::SAMPLER_FLAGS_MASK)) {
		return ERR_INVALID_PARAMETER;
	}
	if (p_texture->render_target || p_texture->free_pending) {
		return ERR_ALREADY_IN_USE;
	}
	return OK;
}

void FixedFunctionTextureStorage::_commit_allocation(FFTexture *const p_texture, const Size2i &p_size, const Image::Format p_format, const uint32_t p_flags, const uint8_t p_sampler_flags) {
	_invalidate_msdf(p_texture);
	p_texture->upload_failed = false;
	p_texture->image.unref();
	p_texture->pending_decoded_image.unref();
	_discard_cpu_sample(p_texture);
	p_texture->panorama_average_rgba = 0;
	p_texture->panorama_sky_rgba = 0;
	p_texture->panorama_ground_rgba = 0;
	p_texture->size = p_texture->image_size = p_size;
	p_texture->format = p_format;
	p_texture->flags = p_flags;
	p_texture->sampler_flags = p_sampler_flags;
	p_texture->allocated = true;
	p_texture->size_overridden = false;
}

Error FixedFunctionTextureStorage::texture_allocate_2d(const RID p_texture, const Size2i &p_size, const Image::Format p_format, const uint32_t p_flags, const uint8_t p_sampler_flags) {
	FFTexture *const texture = _get_texture(p_texture);
	Error error = _validate_allocation(texture, p_size, p_format, p_sampler_flags);
	if (error != OK) {
		return error;
	}
	if (_updating || texture->upload_pending) {
		return ERR_BUSY;
	}
	const FFUpdateScope update_scope(_updating);
	error = _release_device_texture(texture);
	if (error != OK) {
		return error;
	}
	if (texture->upload_pending || texture->free_pending) {
		return ERR_SKIP;
	}
	_commit_allocation(texture, p_size, p_format, p_flags, p_sampler_flags);
	return OK;
}

Error FixedFunctionTextureStorage::texture_set_flags(const RID p_texture, const uint32_t p_flags, const uint8_t p_sampler_flags) {
	FFTexture *const texture = _get_texture(p_texture);
	if (!texture || (p_sampler_flags & ~FixedFunctionGraphicsDevice::SAMPLER_FLAGS_MASK)) {
		return ERR_INVALID_PARAMETER;
	}
	if (texture->free_pending) {
		return ERR_ALREADY_IN_USE;
	}
	texture->flags = p_flags;
	texture->sampler_flags = p_sampler_flags;
	return OK;
}

uint32_t FixedFunctionTextureStorage::texture_get_flags(const RID p_texture) const {
	const FFTexture *const texture = _get_texture(p_texture);
	ERR_FAIL_COND_V(!texture, 0);
	return texture->flags;
}

Image::Format FixedFunctionTextureStorage::texture_get_format(const RID p_texture) const {
	const FFTexture *const texture = _get_texture(p_texture);
	ERR_FAIL_COND_V(!texture, Image::FORMAT_L8);
	return texture->format;
}

Size2i FixedFunctionTextureStorage::texture_get_image_size(const RID p_texture) const {
	const FFTexture *const texture = _get_texture(p_texture);
	ERR_FAIL_COND_V(!texture, Size2i());
	return texture->image_size;
}

Error FixedFunctionTextureStorage::texture_set_size_override(const RID p_texture, const Size2i &p_size) {
	FFTexture *const texture = _get_texture(p_texture);
	if (!texture || p_size.x <= 0 || p_size.y <= 0 || p_size.x > Image::MAX_WIDTH || p_size.y > Image::MAX_HEIGHT) {
		return ERR_INVALID_PARAMETER;
	}
	if (texture->render_target || texture->free_pending) {
		return ERR_ALREADY_IN_USE;
	}
	texture->size = p_size;
	texture->size_overridden = true;
	return OK;
}

Error FixedFunctionTextureStorage::texture_set_path(const RID p_texture, const String &p_path) {
	FFTexture *const texture = _get_texture(p_texture);
	if (!texture) {
		return ERR_INVALID_PARAMETER;
	}
	if (texture->free_pending) {
		return ERR_ALREADY_IN_USE;
	}
	texture->path = p_path;
	return OK;
}

String FixedFunctionTextureStorage::texture_get_path(const RID p_texture) const {
	const FFTexture *const texture = _get_texture(p_texture);
	ERR_FAIL_COND_V(!texture, String());
	return texture->path;
}

Error FixedFunctionTextureStorage::texture_set_size(const RID p_texture, const Size2i &p_size) {
	FFTexture *const texture = _get_texture(p_texture);
	if (!texture || p_size.x < 0 || p_size.y < 0) {
		return ERR_INVALID_PARAMETER;
	}
	if (texture->render_target || texture->image.is_valid() || texture->allocated || texture->free_pending) {
		return ERR_ALREADY_IN_USE;
	}
	texture->size = texture->image_size = p_size;
	return OK;
}

Size2i FixedFunctionTextureStorage::texture_get_size(const RID p_texture) const {
	const FFTexture *const texture = _get_texture(p_texture);
	ERR_FAIL_COND_V(!texture, Size2i());
	return texture->size;
}

Error FixedFunctionTextureStorage::texture_set_sampler_flags(const RID p_texture, const uint8_t p_flags) {
	FFTexture *const texture = _get_texture(p_texture);
	if (!texture || (p_flags & ~FixedFunctionGraphicsDevice::SAMPLER_FLAGS_MASK)) {
		return ERR_INVALID_PARAMETER;
	}
	if (texture->free_pending) {
		return ERR_ALREADY_IN_USE;
	}
	texture->sampler_flags = p_flags;
	return OK;
}

uint8_t FixedFunctionTextureStorage::texture_get_sampler_flags(const RID p_texture) const {
	const FFTexture *const texture = _get_texture(p_texture);
	ERR_FAIL_COND_V(!texture, 0);
	return texture->proxy ? texture->proxy->sampler_flags : texture->sampler_flags;
}

uint64_t FixedFunctionTextureStorage::texture_get_cpu_image_version(const RID p_texture, const bool p_for_bake) const {
	const FFTexture *texture = _get_texture(p_texture);
	if (!texture || texture->free_pending) {
		return 0;
	}
	if (texture->proxy) {
		texture = texture->proxy;
	}
	if (texture->free_pending || texture->image.is_null() || (p_for_bake && _frame_number < texture->cpu_image_bake_after)) {
		return 0;
	}
	return texture->cpu_image_version;
}

bool FixedFunctionTextureStorage::texture_get_cpu_rgba8(const RID p_texture, Size2i &r_size, Vector<uint8_t> &r_data) {
	FFTexture *texture = _get_texture(p_texture);
	if (!texture || texture->free_pending) {
		return false;
	}
	if (texture->proxy) {
		texture = texture->proxy;
	}
	if (texture->free_pending || texture->image.is_null()) {
		return false;
	}
	const Ref<Image> &source = texture->image;
	if (source->get_format() == Image::FORMAT_RGBA8) {
		r_data = source->get_data();
	} else {
		if (!texture->cpu_sample_rgba.size()) {
			Ref<Image> base = source;
			if (source->has_mipmaps()) {
				base = source->duplicate();
				base->clear_mipmaps();
			}
			Ref<Image> decoded;
			if (FixedFunctionGraphicsDevice::prepare_rgba8_upload(base, decoded) != OK) {
				return false;
			}
			texture->cpu_sample_rgba = decoded->get_data();
			_cpu_sample_textures.insert(texture);
		}
		texture->cpu_sample_frame = _frame_number;
		r_data = texture->cpu_sample_rgba;
	}
	r_size = texture->image_size;
	return true;
}

Error FixedFunctionTextureStorage::texture_set_force_redraw_if_visible(const RID p_texture, const bool p_enable) {
	if (_clearing) {
		return ERR_UNCONFIGURED;
	}
	FFTexture *const texture = _get_texture(p_texture);
	if (!texture) {
		return ERR_INVALID_PARAMETER;
	}
	if (texture->free_pending) {
		return ERR_ALREADY_IN_USE;
	}
	texture->redraw_if_visible = p_enable;
	return OK;
}

bool FixedFunctionTextureStorage::texture_get_force_redraw_if_visible(const RID p_texture) const {
	const FFTexture *const texture = _get_texture(p_texture);
	ERR_FAIL_COND_V(!texture, false);
	return !texture->free_pending && texture->redraw_if_visible;
}

Error FixedFunctionTextureStorage::_validate_data(const FFTexture *const p_texture, const Ref<Image> &p_image) const {
	if (_clearing) {
		return ERR_UNCONFIGURED;
	}
	if (!p_texture || p_image.is_null() || p_image->is_empty()) {
		return ERR_INVALID_PARAMETER;
	}
	if (p_texture->render_target || p_texture->free_pending) {
		return ERR_ALREADY_IN_USE;
	}
	if (p_texture->allocated && (p_texture->format != p_image->get_format() || p_texture->image_size.x != p_image->get_width() || p_texture->image_size.y != p_image->get_height())) {
		return ERR_INVALID_PARAMETER;
	}
	return OK;
}

// Mirrors Image::decompress() without allocating the decoded image.
bool FixedFunctionTextureStorage::_can_decompress(const Image::Format p_format) {
	if ((p_format >= Image::FORMAT_DXT1 && p_format <= Image::FORMAT_RGTC_RG) || p_format == Image::FORMAT_DXT5_RA_AS_RG) {
		return Image::_image_decompress_bc != nullptr;
	}
	if (p_format >= Image::FORMAT_BPTC_RGBA && p_format <= Image::FORMAT_BPTC_RGBFU) {
		return Image::_image_decompress_bptc != nullptr;
	}
	if (p_format == Image::FORMAT_ETC) {
		return Image::_image_decompress_etc1 != nullptr;
	}
	if (p_format >= Image::FORMAT_ETC2_R11 && p_format <= Image::FORMAT_ETC2_RA_AS_RG) {
		return Image::_image_decompress_etc2 != nullptr;
	}
	if ((p_format >= Image::FORMAT_ASTC_4x4 && p_format <= Image::FORMAT_ASTC_8x8_HDR) || (p_format >= Image::FORMAT_ASTC_6x6 && p_format <= Image::FORMAT_ASTC_6x6_HDR)) {
		return Image::_image_decompress_astc != nullptr;
	}
	return false;
}

Error FixedFunctionTextureStorage::_prepare_data(const Ref<Image> &p_image, Ref<Image> &r_snapshot, Ref<Image> *const r_decoded) const {
	// Check whether a legal upload can be derived, without restricting canonical CPU dimensions.
	if (_device.get_capabilities().max_texture_stages) {
		Size2i upload_size;
		const Error size_error = _device.get_texture_upload_size(p_image->get_width(), p_image->get_height(), upload_size);
		if (size_error != OK) {
			return size_error;
		}
	}
	// Copy explicitly: an already-borrowed writable pointer must not mutate accepted bytes.
	const Vector<uint8_t> &source = p_image->get_data();
	Vector<uint8_t> data;
	const Error error = data.resize(source.size());
	if (error != OK) {
		return error;
	}
	memcpy(data.ptrw(), source.ptr(), source.size());
	r_snapshot = Image::create_from_data(p_image->get_width(), p_image->get_height(), p_image->has_mipmaps(), p_image->get_format(), data);
	if (r_snapshot->is_empty()) {
		return ERR_CANT_CREATE;
	}
	if (r_snapshot->is_compressed()) {
		if (_device.accepts_source_texture_images() || _device.can_upload_compressed_texture(r_snapshot)) {
			// Require the fallback decoder before accepting the original compressed image.
			return _can_decompress(r_snapshot->get_format()) ? OK : ERR_UNAVAILABLE;
		}
		if (r_decoded) {
			return FixedFunctionGraphicsDevice::prepare_rgba8_upload(r_snapshot, *r_decoded);
		}
		// Deferred requests decode one image at a time during upload. Decoding here would keep
		// every RGBA8 copy alive until the next idle point, which exhausts a 32-bit address
		// space while a scene loads many textures between frames.
		return _can_decompress(r_snapshot->get_format()) ? OK : ERR_UNAVAILABLE;
	}
	return OK;
}

void FixedFunctionTextureStorage::_commit_data(FFTexture *const p_texture, const Ref<Image> &p_snapshot) {
	_invalidate_msdf(p_texture);
	p_texture->upload_failed = false;
	p_texture->image = p_snapshot;
	// Allow a complete frame without edits before requesting a new AO bake.
	if (p_texture->cpu_image_version) {
		p_texture->cpu_image_bake_after = _frame_number + 2;
	}
	p_texture->cpu_image_version = ++_cpu_image_version;
	p_texture->pending_decoded_image.unref();
	_discard_cpu_sample(p_texture);
	p_texture->panorama_average_rgba = 0;
	p_texture->panorama_sky_rgba = 0;
	p_texture->panorama_ground_rgba = 0;
	p_texture->format = p_snapshot->get_format();
	p_texture->image_size.x = p_snapshot->get_width();
	p_texture->image_size.y = p_snapshot->get_height();
	if (!p_texture->size_overridden) {
		p_texture->size = p_texture->image_size;
	}
}

bool FixedFunctionTextureStorage::_is_upload_resource_error(const Error p_error) {
	return p_error == ERR_INVALID_DATA || p_error == ERR_UNAVAILABLE || p_error == ERR_CANT_CREATE ||
			p_error == ERR_OUT_OF_MEMORY || p_error == ERR_INVALID_PARAMETER || p_error == FAILED;
}

Error FixedFunctionTextureStorage::_create_device_texture(FFTexture *const p_texture, const Ref<Image> &p_image, RID &r_native, const bool p_allow_during_frame) {
	if (_device.accepts_source_texture_images()) {
		return _device.texture_create(p_image, r_native, p_allow_during_frame);
	}
	Error error = ERR_UNAVAILABLE;
	if (p_image->is_compressed() && _device.can_upload_compressed_texture(p_image)) {
		error = _device.texture_create(p_image, r_native, p_allow_during_frame);
		if (error != OK && error != ERR_UNAVAILABLE && error != FAILED && error != ERR_OUT_OF_MEMORY) {
			return error;
		}
		if (error != OK && (p_texture->free_pending || ((p_allow_during_frame || p_texture->upload_pending) && p_texture->image != p_image))) {
			return ERR_SKIP;
		}
	}
	if (error != OK) {
		Ref<Image> upload;
		error = FixedFunctionGraphicsDevice::prepare_rgba8_upload(p_image, upload, true);
		if (error != OK) {
			return error;
		}
		if (p_image->is_compressed() && p_texture->upload_pending && !p_texture->free_pending && p_texture->image == p_image) {
			p_texture->pending_decoded_image = upload;
		}
		error = _device.texture_create(upload, r_native, p_allow_during_frame);
	}
	return error;
}

Error FixedFunctionTextureStorage::_upload_data(FFTexture *const p_texture, const Ref<Image> &p_image, bool *const r_creation_failed) {
	if (r_creation_failed) {
		*r_creation_failed = true;
	}
	RID replacement;
	Error error = _create_device_texture(p_texture, p_image, replacement, false);
	if (error != OK) {
		return error;
	}
	if (r_creation_failed) {
		*r_creation_failed = false;
	}
	error = _release_device_texture(p_texture);
	if (error != OK) {
		// Retain ownership even if cleanup fails, so clear can retry this native release.
		if (_device.texture_free(replacement) != OK) {
			_retired_device_textures.push_back(replacement);
		}
		return error;
	}
	p_texture->device_texture = replacement;
	return OK;
}

Error FixedFunctionTextureStorage::texture_set_data(const RID p_texture, const Ref<Image> &p_image) {
	FFTexture *const texture = _get_texture(p_texture);
	const Error error = _validate_data(texture, p_image);
	if (error != OK) {
		return error;
	}
	if (_updating || texture->upload_pending) {
		return ERR_BUSY;
	}
	Ref<Image> snapshot, decoded;
	const Error prepare_error = _prepare_data(p_image, snapshot, &decoded);
	if (prepare_error != OK) {
		return prepare_error;
	}
	const FFUpdateScope update_scope(_updating);
	const Error upload_error = _upload_data(texture, decoded.is_valid() ? decoded : snapshot);
	if (upload_error == OK) {
		if (texture->upload_pending || texture->free_pending) {
			return ERR_SKIP;
		}
		_commit_data(texture, snapshot);
	}
	return upload_error;
}

Error FixedFunctionTextureStorage::_patch_data(const FFTexture *const p_texture, const Ref<Image> &p_image, const Rect2i &p_source, const Point2i &p_destination, Ref<Image> &r_image) const {
	r_image.unref();
	if (_clearing) {
		return ERR_UNCONFIGURED;
	}
	if (!p_texture || p_image.is_null() || p_image->is_empty()) {
		return ERR_INVALID_PARAMETER;
	}
	if (p_texture->render_target || p_texture->free_pending) {
		return ERR_ALREADY_IN_USE;
	}
	if (p_texture->image.is_null()) {
		return ERR_UNCONFIGURED;
	}
	if (p_image->is_compressed() || p_texture->image->is_compressed() || p_texture->image->has_mipmaps()) {
		return ERR_UNAVAILABLE;
	}
	if (p_image->get_format() != p_texture->image->get_format() || p_source.position.x < 0 || p_source.position.y < 0 ||
			p_source.size.x < 0 || p_source.size.y < 0 || p_destination.x < 0 || p_destination.y < 0) {
		return ERR_INVALID_PARAMETER;
	}
	// Widen before adding: invalid rectangle endpoints must not overflow or be clipped.
	if (int64_t(p_source.position.x) + p_source.size.x > p_image->get_width() ||
			int64_t(p_source.position.y) + p_source.size.y > p_image->get_height() ||
			int64_t(p_destination.x) + p_source.size.x > p_texture->image->get_width() ||
			int64_t(p_destination.y) + p_source.size.y > p_texture->image->get_height()) {
		return ERR_INVALID_PARAMETER;
	}
	if (!p_source.size.x || !p_source.size.y) {
		return OK;
	}
	r_image = p_texture->image->duplicate();
	r_image->blit_rect(p_image, p_source, p_destination);
	return OK;
}

Error FixedFunctionTextureStorage::texture_set_data_partial(const RID p_texture, const Ref<Image> &p_image, const Rect2i &p_source, const Point2i &p_destination) {
	FFTexture *const texture = _get_texture(p_texture);
	if (_updating || (texture && texture->upload_pending)) {
		return ERR_BUSY;
	}
	Ref<Image> replacement;
	const Error error = _patch_data(texture, p_image, p_source, p_destination, replacement);
	return error != OK || replacement.is_null() ? error : texture_set_data(p_texture, replacement);
}

void FixedFunctionTextureStorage::_queue_upload(FFTexture *const p_texture) {
	if (p_texture->upload_on_use && !p_texture->device_texture.is_valid()) {
		return;
	}
	if (!p_texture->upload_pending) {
		_pending_uploads.insert(p_texture);
		p_texture->upload_pending = true;
	}
}

void FixedFunctionTextureStorage::_cancel_upload(FFTexture *const p_texture) {
	if (p_texture->upload_pending) {
		_pending_uploads.erase(p_texture);
		p_texture->upload_pending = false;
		p_texture->pending_decoded_image.unref();
	}
}

Error FixedFunctionTextureStorage::texture_request_allocate_2d(const RID p_texture, const Size2i &p_size, const Image::Format p_format, const uint32_t p_flags, const uint8_t p_sampler_flags) {
	FFTexture *const texture = _get_texture(p_texture);
	const Error error = _validate_allocation(texture, p_size, p_format, p_sampler_flags);
	if (error != OK) {
		return error;
	}
	_commit_allocation(texture, p_size, p_format, p_flags, p_sampler_flags);
	_queue_upload(texture);
	return OK;
}

Error FixedFunctionTextureStorage::texture_request_data(const RID p_texture, const Ref<Image> &p_image) {
	FFTexture *const texture = _get_texture(p_texture);
	const Error error = _validate_data(texture, p_image);
	if (error != OK) {
		return error;
	}
	Ref<Image> snapshot;
	const Error prepare_error = _prepare_data(p_image, snapshot, nullptr);
	if (prepare_error != OK) {
		return prepare_error;
	}
	_commit_data(texture, snapshot);
	_queue_upload(texture);
	return OK;
}

Error FixedFunctionTextureStorage::texture_request_data_partial(const RID p_texture, const Ref<Image> &p_image, const Rect2i &p_source, const Point2i &p_destination) {
	FFTexture *const texture = _get_texture(p_texture);
	Ref<Image> replacement;
	const Error error = _patch_data(texture, p_image, p_source, p_destination, replacement);
	if (error == OK && replacement.is_valid()) {
		_commit_data(texture, replacement);
		_queue_upload(texture);
	}
	return error;
}

Error FixedFunctionTextureStorage::request_free(const RID p_rid) {
	if (_clearing) {
		return ERR_UNCONFIGURED;
	}
	FFRenderTarget *const target = _get_render_target(p_rid);
	FFTexture *const texture = _get_texture(target ? target->texture : p_rid);
	if (!texture) {
		return ERR_INVALID_PARAMETER;
	}
	if (!target && texture->render_target) {
		return ERR_ALREADY_IN_USE;
	}
	_cancel_upload(texture);
	_pending_releases.insert(texture);
	texture->free_pending = true;
	for (int i = 0; i < DETECT_MAX; i++) {
		texture->detection[i] = FFTextureDetectionData();
	}
	// A native call may still hold its own snapshot; queued CPU image data can go now.
	texture->image.unref();
	_discard_cpu_sample(texture);
	texture->panorama_average_rgba = 0;
	texture->panorama_sky_rgba = 0;
	texture->panorama_ground_rgba = 0;
	return OK;
}

Error FixedFunctionTextureStorage::_release_retired_textures() {
	while (_retired_device_textures.front()) {
		const Error error = _device.texture_free(_retired_device_textures.front()->get());
		if (error != OK) {
			return error;
		}
		_retired_device_textures.pop_front();
	}
	return OK;
}

Error FixedFunctionTextureStorage::_update_pending(const bool p_release_targets) {
	Error error = _release_retired_textures();
	if (error != OK) {
		return error;
	}
	// Retain target records through the logical frame: context/manager may still hold them.
	int release_budget = _pending_releases.size();
	for (RBSet<FFTexture *>::Element *E = _pending_releases.front(); E && release_budget--;) {
		FFTexture *const texture = E->get();
		E = E->next();
		if (texture->render_target && !p_release_targets) {
			continue;
		}
		error = _release_device_texture(texture);
		if (error != OK) {
			return error;
		}
		if (texture->render_target) {
			_free_render_target(texture->render_target);
		} else {
			_free_texture(texture);
		}
	}
	bool prepared = false;
	// Bound work admitted reentrantly by native window callbacks to this update's budget.
	int upload_budget = _pending_uploads.size();
	while (_pending_uploads.front() && upload_budget--) {
		FFTexture *const texture = _pending_uploads.front()->get();
		const Ref<Image> snapshot = texture->image;
		const Ref<Image> upload = texture->pending_decoded_image.is_valid() ? texture->pending_decoded_image : snapshot;
		if (snapshot.is_valid() && !prepared) {
			error = _device.prepare_resources();
			if (error != OK) {
				return error;
			}
			prepared = true;
		}
		if (texture->free_pending) {
			continue;
		}
		if (texture->image != snapshot) {
			return ERR_SKIP;
		}
		bool creation_failed = false;
		error = upload.is_valid() ? _upload_data(texture, upload, &creation_failed) : _release_device_texture(texture);
		if (error != OK && (!creation_failed || !_is_upload_resource_error(error))) {
			return error;
		}
		if (texture->free_pending) {
			continue;
		}
		// A newer CPU request must not be cleared by completion of this older upload.
		if (texture->image != snapshot) {
			return ERR_SKIP;
		}
		// Keep the accepted CPU image, but prevent sampling the previous native revision.
		texture->upload_failed = creation_failed;
		_cancel_upload(texture);
		if (creation_failed) {
			ERR_PRINT(vformat("Fixed Function could not upload texture '%s' (Error %d).", texture->path, error));
			error = _release_device_texture(texture);
			if (error != OK) {
				return error;
			}
		}
	}
	return _pending_uploads.is_empty() ? OK : ERR_SKIP;
}

void FixedFunctionTextureStorage::_discard_cpu_sample(FFTexture *const p_texture) {
	if (!p_texture->cpu_sample_rgba.is_empty()) {
		_cpu_sample_textures.erase(p_texture);
		p_texture->cpu_sample_rgba.clear();
	}
}

void FixedFunctionTextureStorage::advance_frame(const uint64_t p_frame_number) {
	_frame_number = p_frame_number;
	if (_direct_render_target.is_valid()) {
		// A window back buffer is not persistent storage after presentation.
		_get_render_target(_direct_render_target)->allocated_size = Size2i();
	}
	for (RBSet<FFTexture *>::Element *E = _cpu_sample_textures.front(); E;) {
		FFTexture *const texture = E->get();
		E = E->next();
		// Streamed AO can reuse the last frame's sample. Idle copies can be decoded again.
		if (_frame_number - texture->cpu_sample_frame > 1) {
			_discard_cpu_sample(texture);
		}
	}
}

Error FixedFunctionTextureStorage::update_pending(const bool p_release_targets) {
	if (_updating) {
		return ERR_BUSY;
	}
	const FFUpdateScope update_scope(_updating);
	return _update_pending(p_release_targets);
}

Ref<Image> FixedFunctionTextureStorage::texture_get_data(const RID p_texture) const {
	const FFTexture *const texture = _get_texture(p_texture);
	ERR_FAIL_COND_V(!texture, Ref<Image>());
	if (texture->render_target) {
		return _read_render_target(*texture);
	}
	return texture->image.is_valid() ? Ref<Image>(texture->image->duplicate()) : Ref<Image>();
}

Error FixedFunctionTextureStorage::texture_get_device_texture(const RID p_texture, RID &r_device_texture) const {
	r_device_texture = RID();
	const FFTexture *texture = _get_texture(p_texture);
	if (!texture) {
		return ERR_INVALID_PARAMETER;
	}
	if (texture->free_pending) {
		return ERR_SKIP;
	}
	if (texture->proxy) {
		texture = texture->proxy;
	}
	if (texture->upload_pending || texture->free_pending) {
		return ERR_SKIP;
	}
	if (texture->render_target) {
		if (!_device.get_capabilities().render_target_opaque) {
			return ERR_UNAVAILABLE;
		}
		if (texture->render_target->allocated_size != texture->size || !texture->size.x || !texture->size.y) {
			return ERR_UNCONFIGURED;
		}
	}
	if (texture->upload_failed || !texture->device_texture.is_valid()) {
		return ERR_UNCONFIGURED;
	}
	r_device_texture = texture->device_texture;
	return OK;
}

FixedFunctionTextureStorage::FFTexture *FixedFunctionTextureStorage::_get_first_upload(const RID p_texture) const {
	FFTexture *texture = _get_texture(p_texture);
	if (!texture || texture->free_pending || _clearing) {
		return nullptr;
	}
	if (texture->proxy) {
		texture = texture->proxy;
	}
	if (!texture->upload_on_use || texture->render_target || texture->free_pending || texture->upload_pending ||
			texture->upload_failed || texture->device_texture.is_valid() || texture->image.is_null()) {
		return nullptr;
	}
	return texture;
}

bool FixedFunctionTextureStorage::texture_can_upload_on_use(const RID p_texture) const {
	return _get_first_upload(p_texture) != nullptr;
}

Error FixedFunctionTextureStorage::texture_get_or_upload_device_texture(const RID p_texture, RID &r_device_texture) {
	const Error lookup = texture_get_device_texture(p_texture, r_device_texture);
	if (lookup != ERR_UNCONFIGURED) {
		return lookup;
	}
	FFTexture *const texture = _get_first_upload(p_texture);
	if (!texture) {
		return lookup;
	}
	if (_updating) {
		return ERR_SKIP;
	}
	const FFUpdateScope update_scope(_updating);
	const Ref<Image> snapshot = texture->image;
	RID native;
	const Error error = _create_device_texture(texture, snapshot, native, true);
	if (texture->free_pending || texture->image != snapshot) {
		// A native callback replaced or freed this image. Retire the obsolete upload at idle.
		if (native.is_valid()) {
			_retired_device_textures.push_back(native);
		}
		return ERR_SKIP;
	}
	if (error != OK) {
		if (!_is_upload_resource_error(error)) {
			return error == ERR_BUSY ? ERR_SKIP : error;
		}
		texture->upload_failed = true;
		ERR_PRINT(vformat("Fixed Function could not upload texture '%s' (Error %d).", texture->path, error));
		return ERR_UNCONFIGURED;
	}
	texture->device_texture = native;
	// Re-resolve the original RID in case a proxy changed during the native call.
	const Error resolved = texture_get_device_texture(p_texture, r_device_texture);
	return resolved == ERR_UNCONFIGURED && texture_can_upload_on_use(p_texture) ? ERR_SKIP : resolved;
}

Error FixedFunctionTextureStorage::texture_set_proxy(const RID p_texture, const RID p_proxy) {
	FFTexture *const texture = _get_texture(p_texture);
	FFTexture *const proxy = p_proxy.is_valid() ? _get_texture(p_proxy) : nullptr;
	if (!texture || (p_proxy.is_valid() && !proxy)) {
		return ERR_INVALID_PARAMETER;
	}
	if (texture->render_target || texture->free_pending || (proxy && proxy->free_pending)) {
		return ERR_ALREADY_IN_USE;
	}
	// Validate before detaching the old proxy. Rejected changes leave it intact.
	for (FFTexture *current = proxy; current; current = current->proxy) {
		if (current == texture) {
			return ERR_INVALID_PARAMETER;
		}
	}
	if (texture->proxy) {
		texture->proxy->proxy_owners.erase(texture);
	}
	texture->proxy = proxy;
	if (proxy) {
		proxy->proxy_owners.insert(texture);
	}
	return OK;
}

RID FixedFunctionTextureStorage::texture_get_proxy(const RID p_texture) const {
	const FFTexture *const texture = _get_texture(p_texture);
	ERR_FAIL_COND_V(!texture, RID());
	return texture->proxy ? texture->proxy->self : RID();
}

Size2i FixedFunctionTextureStorage::texture_size_with_proxy(RID p_texture) const {
	if (_canvas_texture_owner.owns(p_texture)) {
		RSE::CanvasItemTextureFilter filter = RSE::CANVAS_ITEM_TEXTURE_FILTER_DEFAULT;
		RSE::CanvasItemTextureRepeat repeat = RSE::CANVAS_ITEM_TEXTURE_REPEAT_DEFAULT;
		if (canvas_texture_resolve(p_texture, filter, repeat) != OK || !p_texture.is_valid()) {
			return Size2i();
		}
	}
	const FFTexture *const texture = _get_texture(p_texture);
	ERR_FAIL_COND_V(!texture, Size2i());
	return texture->proxy ? texture->proxy->size : texture->size;
}

RID FixedFunctionTextureStorage::texture_get_render_target(const RID p_texture) const {
	const FFTexture *texture = _get_texture(p_texture);
	ERR_FAIL_COND_V(!texture, RID());
	if (texture->proxy) {
		texture = texture->proxy;
	}
	return texture->render_target ? texture->render_target->self : RID();
}

RID FixedFunctionTextureStorage::render_target_create() {
	if (_clearing) {
		return RID();
	}
	FFRenderTarget *const target = memnew(FFRenderTarget);
	target->self = _render_target_owner.make_rid(target);
	target->texture = texture_create();
	_get_texture(target->texture)->render_target = target;
	_get_texture(target->texture)->format = Image::FORMAT_RGB8;
	_render_targets.push_back(target);
	return target->self;
}

Error FixedFunctionTextureStorage::render_target_set_position(const RID p_render_target, const int p_x, const int p_y) {
	FFRenderTarget *const target = _get_render_target(p_render_target);
	if (!target) {
		return ERR_INVALID_PARAMETER;
	}
	if (_get_texture(target->texture)->free_pending) {
		return ERR_ALREADY_IN_USE;
	}
	// Assign integer fields directly; 3.x's Rect2i constructor passes through real_t.
	if (render_target_get_flag(p_render_target, RENDER_TARGET_DIRECT_TO_SCREEN) && target->rect.position != Point2i(p_x, p_y)) {
		target->allocated_size = Size2i();
	}
	target->rect.position.x = p_x;
	target->rect.position.y = p_y;
	return OK;
}

Error FixedFunctionTextureStorage::render_target_set_size(const RID p_render_target, const int p_width, const int p_height) {
	FFRenderTarget *const target = _get_render_target(p_render_target);
	if (!target || p_width < 0 || p_height < 0) {
		return ERR_INVALID_PARAMETER;
	}
	if (_get_texture(target->texture)->free_pending) {
		return ERR_ALREADY_IN_USE;
	}
	target->rect.size.x = p_width;
	target->rect.size.y = p_height;
	FFTexture *const texture = _get_texture(target->texture);
	texture->size = texture->image_size = target->rect.size;
	return OK;
}

Error FixedFunctionTextureStorage::render_target_set_flag(const RID p_render_target, const FFRenderTargetFlag p_flag, const bool p_enabled) {
	const Error error = _validate_render_target_change(p_render_target);
	if (error != OK) {
		return error;
	}
	if (p_flag >= RENDER_TARGET_FLAG_MAX) {
		return ERR_INVALID_PARAMETER;
	}
	if (p_enabled) {
		const FixedFunctionGraphicsDevice::FFCapabilities &caps = _device.get_capabilities();
		if (p_flag == RENDER_TARGET_TRANSPARENT && (!caps.render_target_transparent || _direct_render_target == p_render_target)) {
			return ERR_UNAVAILABLE;
		}
		if (p_flag == RENDER_TARGET_DIRECT_TO_SCREEN && (!caps.render_direct_to_screen || (_direct_render_target.is_valid() && _direct_render_target != p_render_target) || render_target_get_flag(p_render_target, RENDER_TARGET_TRANSPARENT))) {
			return ERR_UNAVAILABLE;
		}
		if (p_flag == RENDER_TARGET_USE_32_BPC_DEPTH) {
			return ERR_UNAVAILABLE;
		}
	}
	// Like GLES2, HDR requests fall back to LDR. VFLIP is applied when consuming the
	// texture; other accepted flags are 3D/effect/allocation hints for this 2D profile.
	FFRenderTarget *const target = _get_render_target(p_render_target);
	const uint16_t mask = uint16_t(1u << p_flag);
	if (p_flag == RENDER_TARGET_DIRECT_TO_SCREEN && bool(target->flags & mask) != p_enabled) {
		const Error released = _release_device_texture(_get_texture(target->texture));
		if (released != OK) {
			return released;
		}
		target->allocated_size = Size2i();
		_direct_render_target = p_enabled ? p_render_target : RID();
	}
	if (p_flag == RENDER_TARGET_TRANSPARENT && bool(target->flags & mask) != p_enabled) {
		// Like a size change, invalidate old backing until allocation commits the new format.
		target->allocated_size = Size2i();
		_get_texture(target->texture)->format = p_enabled ? Image::FORMAT_RGBA8 : Image::FORMAT_RGB8;
	}
	if (p_enabled) {
		target->flags |= mask;
	} else {
		target->flags &= ~mask;
	}
	return OK;
}

bool FixedFunctionTextureStorage::render_target_get_flag(const RID p_render_target, const FFRenderTargetFlag p_flag) const {
	const FFRenderTarget *const target = _get_render_target(p_render_target);
	ERR_FAIL_COND_V(!target || p_flag >= RENDER_TARGET_FLAG_MAX, false);
	return (target->flags & (1u << p_flag)) != 0;
}

Error FixedFunctionTextureStorage::render_target_set_msaa(const RID p_render_target, const uint32_t p_samples) {
	const Error error = _validate_render_target_change(p_render_target);
	if (error != OK) {
		return error;
	}
	return p_samples ? ERR_UNAVAILABLE : OK;
}

void FixedFunctionTextureStorage::warn_unsupported_msaa() {
	WARN_PRINT_ONCE("Fixed Function does not support viewport MSAA. Rendering without MSAA.");
}

Error FixedFunctionTextureStorage::render_target_set_fxaa(const RID p_render_target, const bool p_enabled) {
	const Error error = _validate_render_target_change(p_render_target);
	if (error != OK) {
		return error;
	}
	return p_enabled ? ERR_UNAVAILABLE : OK;
}

Error FixedFunctionTextureStorage::render_target_set_debanding(const RID p_render_target, const bool p_enabled) {
	// Optional post-processing hint. Keep the ordinary render target usable.
	return _validate_render_target_change(p_render_target);
}

Error FixedFunctionTextureStorage::render_target_set_sharpen_intensity(const RID p_render_target, const float p_intensity) {
	const Error error = _validate_render_target_change(p_render_target);
	if (error != OK) {
		return error;
	}
	if (Math::is_nan(p_intensity) || Math::is_inf(p_intensity) || p_intensity < 0) {
		return ERR_INVALID_PARAMETER;
	}
	return p_intensity > 0 ? ERR_UNAVAILABLE : OK;
}

Error FixedFunctionTextureStorage::render_target_allocate(const RID p_render_target) {
	FFRenderTarget *const target = _get_render_target(p_render_target);
	if (!target) {
		return ERR_INVALID_PARAMETER;
	}
	FFTexture *const texture = _get_texture(target->texture);
	if (texture->free_pending) {
		return ERR_SKIP;
	}
	if (_updating) {
		return ERR_BUSY;
	}
	const FFUpdateScope update_scope(_updating);
	if (_direct_render_target == p_render_target) {
		return OK;
	}
	if (!target->rect.size.x || !target->rect.size.y) {
		const Error error = _release_device_texture(texture);
		if (error == OK) {
			target->allocated_size = Size2i();
		}
		return error;
	}
	if (texture->device_texture.is_valid() && target->allocated_size == target->rect.size) {
		return OK;
	}
	RID replacement;
	const Size2i requested_size = target->rect.size;
	Error error = _device.texture_create_render_target(requested_size.x, requested_size.y, replacement, (target->flags & (1 << RENDER_TARGET_TRANSPARENT)) != 0);
	if (error != OK) {
		if (error == ERR_OUT_OF_MEMORY || error == ERR_CANT_CREATE) {
			if (target->failed_allocation_size != requested_size) {
				ERR_PRINT(_device.get_resolution_error_message(requested_size));
				target->failed_allocation_size = requested_size;
			}
			// No device pass has begun and the previous texture is still owned.
			// Abort this frame cleanly; retry after a resize or resource recovery.
			return ERR_SKIP;
		}
		return error;
	}
	target->failed_allocation_size = Size2i();
	error = _release_device_texture(texture);
	if (error != OK) {
		if (_device.texture_free(replacement) != OK) {
			_retired_device_textures.push_back(replacement);
		}
		return error;
	}
	texture->device_texture = replacement;
	target->allocated_size = requested_size;
	return OK;
}

Rect2i FixedFunctionTextureStorage::render_target_get_rect(const RID p_render_target) const {
	const FFRenderTarget *const target = _get_render_target(p_render_target);
	ERR_FAIL_COND_V(!target, Rect2i());
	return target->rect;
}

RID FixedFunctionTextureStorage::render_target_get_texture(const RID p_render_target) const {
	const FFRenderTarget *const target = _get_render_target(p_render_target);
	ERR_FAIL_COND_V(!target, RID());
	return target->texture;
}

bool FixedFunctionTextureStorage::render_target_is_ready(const RID p_render_target) const {
	const FFRenderTarget *const target = _get_render_target(p_render_target);
	ERR_FAIL_COND_V(!target, false);
	if (_direct_render_target == p_render_target) {
		return target->rect.has_area() && target->allocated_size == target->rect.size && !(target->flags & FFRenderTarget::FLAG_DRAW_FAILED);
	}
	RID native;
	return !(target->flags & FFRenderTarget::FLAG_DRAW_FAILED) && texture_get_device_texture(target->texture, native) == OK && _device.texture_is_render_target_ready(native);
}

Error FixedFunctionTextureStorage::render_target_set_failed(const RID p_render_target, const bool p_failed) {
	FFRenderTarget *const target = _get_render_target(p_render_target);
	if (!target) {
		return ERR_INVALID_PARAMETER;
	}
	if (p_failed) {
		target->flags |= FFRenderTarget::FLAG_DRAW_FAILED;
	} else {
		target->flags &= ~FFRenderTarget::FLAG_DRAW_FAILED;
		if (_direct_render_target == p_render_target) {
			target->allocated_size = target->rect.size;
		}
	}
	return OK;
}

bool FixedFunctionTextureStorage::render_target_has_failed(const RID p_render_target) const {
	const FFRenderTarget *const target = _get_render_target(p_render_target);
	return target && (target->flags & FFRenderTarget::FLAG_DRAW_FAILED);
}

Error FixedFunctionTextureStorage::render_target_request_clear(const RID p_render_target, const Color &p_color) {
	FFRenderTarget *const target = _get_render_target(p_render_target);
	if (!target || !Math::is_finite(p_color.r) || !Math::is_finite(p_color.g) || !Math::is_finite(p_color.b) || !Math::is_finite(p_color.a)) {
		return ERR_INVALID_PARAMETER;
	}
	target->clear_color = p_color.clamp();
	target->clear_requested = true;
	return OK;
}

bool FixedFunctionTextureStorage::render_target_is_clear_requested(const RID p_render_target) const {
	const FFRenderTarget *const target = _get_render_target(p_render_target);
	return target && target->clear_requested;
}

Color FixedFunctionTextureStorage::render_target_get_clear_request_color(const RID p_render_target) const {
	const FFRenderTarget *const target = _get_render_target(p_render_target);
	ERR_FAIL_NULL_V(target, Color());
	return target->clear_color;
}

Error FixedFunctionTextureStorage::render_target_disable_clear_request(const RID p_render_target) {
	FFRenderTarget *const target = _get_render_target(p_render_target);
	if (!target) {
		return ERR_INVALID_PARAMETER;
	}
	target->clear_requested = false;
	return OK;
}
Error FixedFunctionTextureStorage::render_target_mark_for_recovery(const RID p_render_target) {
	FFRenderTarget *const target = _get_render_target(p_render_target);
	if (!target) {
		return ERR_INVALID_PARAMETER;
	}
	target->redraw_on_loss = true;
	return OK;
}

bool FixedFunctionTextureStorage::render_target_needs_redraw(const RID p_render_target) const {
	const FFRenderTarget *const target = _get_render_target(p_render_target);
	ERR_FAIL_COND_V(!target, false);
	return target->rect.size.x > 0 && target->rect.size.y > 0 &&
			!_get_texture(target->texture)->free_pending && target->redraw_on_loss && !render_target_has_failed(p_render_target) && !render_target_is_ready(p_render_target);
}

Error FixedFunctionTextureStorage::render_target_mark_used(const RID p_render_target) {
	FFRenderTarget *const target = _get_render_target(p_render_target);
	if (!target) {
		return ERR_INVALID_PARAMETER;
	}
	target->used = true;
	return OK;
}

bool FixedFunctionTextureStorage::render_target_was_used(const RID p_render_target) const {
	const FFRenderTarget *const target = _get_render_target(p_render_target);
	ERR_FAIL_COND_V(!target, false);
	return target->used;
}

Error FixedFunctionTextureStorage::render_target_clear_used(const RID p_render_target) {
	FFRenderTarget *const target = _get_render_target(p_render_target);
	if (!target) {
		return ERR_INVALID_PARAMETER;
	}
	target->used = false;
	return OK;
}

Error FixedFunctionTextureStorage::_release_device_texture(FFTexture *const p_texture) {
	FFMSDFCoverage *const coverage = _msdf_textures.getptr(p_texture);
	if (coverage) {
		// Release the last outline slot first so a partial failure leaves a
		// contiguous cache and any released width can be rebuilt.
		for (int i = FFMSDFCoverage::OUTLINE_LIMIT; i >= 0; i--) {
			RID &mask = coverage->textures[i];
			if (mask.is_valid()) {
				const Error error = _device.texture_free(mask);
				if (error != OK) {
					return error;
				}
				mask = RID();
			}
			if (i == 0) {
				coverage->fill_cached = false;
			} else {
				coverage->outline_widths[i - 1] = 0;
			}
		}
		_msdf_textures.erase(p_texture);
	}
	if (p_texture->device_texture.is_valid()) {
		const Error error = _device.texture_free(p_texture->device_texture);
		if (error != OK) {
			return error;
		}
		p_texture->device_texture = RID();
	}
	return OK;
}

void FixedFunctionTextureStorage::_free_texture(FFTexture *const p_texture) {
	_discard_cpu_sample(p_texture);
	_msdf_textures.erase(p_texture);
	for (List<FFCanvasTexture *>::Element *E = _canvas_textures.front(); E; E = E->next()) {
		FFCanvasTexture *const texture = E->get();
		if (texture->diffuse == p_texture->self) {
			texture->diffuse = RID();
		}
		if (texture->normal == p_texture->self) {
			texture->normal = RID();
		}
		if (texture->specular == p_texture->self) {
			texture->specular = RID();
		}
	}
	_cancel_upload(p_texture);
	_pending_releases.erase(p_texture);
	if (p_texture->proxy) {
		p_texture->proxy->proxy_owners.erase(p_texture);
	}
	for (RBSet<FFTexture *>::Element *E = p_texture->proxy_owners.front(); E; E = E->next()) {
		E->get()->proxy = nullptr;
	}
	_texture_owner.free(p_texture->self);
	_textures.erase(p_texture);
	memdelete(p_texture);
}

void FixedFunctionTextureStorage::_free_render_target(FFRenderTarget *const p_render_target) {
	if (_direct_render_target == p_render_target->self) {
		_direct_render_target = RID();
	}
	_free_texture(_get_texture(p_render_target->texture));
	_render_target_owner.free(p_render_target->self);
	_render_targets.erase(p_render_target);
	memdelete(p_render_target);
}

Error FixedFunctionTextureStorage::free(const RID p_rid) {
	if (_updating) {
		return ERR_BUSY;
	}
	const FFUpdateScope update_scope(_updating);
	FFRenderTarget *const target = _get_render_target(p_rid);
	if (target) {
		FFTexture *const texture = _get_texture(target->texture);
		const bool was_pending = texture->free_pending;
		texture->free_pending = true;
		const Error error = _release_device_texture(texture);
		if (error != OK) {
			texture->free_pending = was_pending || _pending_releases.has(texture);
			return error;
		}
		_free_render_target(target);
		return OK;
	}
	FFTexture *const texture = _get_texture(p_rid);
	if (!texture) {
		return ERR_INVALID_PARAMETER;
	}
	if (texture->render_target) {
		return ERR_ALREADY_IN_USE;
	}
	const bool was_pending = texture->free_pending;
	texture->free_pending = true;
	const Error error = _release_device_texture(texture);
	if (error != OK) {
		texture->free_pending = was_pending || _pending_releases.has(texture);
		return error;
	}
	_free_texture(texture);
	return OK;
}

Error FixedFunctionTextureStorage::clear() {
	if (_updating) {
		return ERR_BUSY;
	}
	const FFUpdateScope update_scope(_updating);
	_clearing = true;
	const Error retired_error = _release_retired_textures();
	if (retired_error != OK) {
		_clearing = false;
		return retired_error;
	}
	// Keep logical records/links intact until all native releases succeed.
	for (List<FFTexture *>::Element *E = _textures.front(); E; E = E->next()) {
		const Error error = _release_device_texture(E->get());
		if (error != OK) {
			_clearing = false;
			return error;
		}
	}
	_clear_records();
	_clearing = false;
	return OK;
}

void FixedFunctionTextureStorage::_clear_records() {
	const LocalVector<RID> canvas_textures = _canvas_texture_owner.get_owned_list();
	for (const RID &texture : canvas_textures) {
		canvas_texture_free(texture);
	}
	while (_render_targets.front()) {
		_free_render_target(_render_targets.front()->get());
	}
	while (_textures.front()) {
		_free_texture(_textures.front()->get());
	}
}

FixedFunctionTextureStorage::FixedFunctionTextureStorage(FixedFunctionGraphicsDevice &p_device) :
		_device(p_device),
		_updating(false),
		_clearing(false) {
}

FixedFunctionTextureStorage::~FixedFunctionTextureStorage() {
	const Error error = clear();
	if (error != OK) {
		ERR_PRINT(String("Fixed Function storage cleanup failed (Error ") + itos(error) + "); native textures remain device-owned until device finalization.");
		// Contract violation: still release CPU records. The device owns the native allocations.
		_clear_records();
	}
}
