#ifndef TEST_FIXED_FUNCTION_DEFERRED_TEXTURES_H
#define TEST_FIXED_FUNCTION_DEFERRED_TEXTURES_H

#include "drivers/fixed_function/core/render_target_manager.h"

#include <vector>

class TestFixedFunctionDeferredTextures {
	// All rendering forwards to the real backend. Hooks exercise request admission
	// during native calls; a one-shot error checks retry without depending on driver loss.
	class FFDevice : public FixedFunctionGraphicsDevice {
		Ref<Image> _replacement;
		RID _texture;
		FixedFunctionGraphicsDevice &_delegate;
		FixedFunctionTextureStorage *_storage;
		int _request;
		int _point;
		int _creations;
		Error _callback_error;
		Error _nested_error;
		Error _injected_error;

		void _apply_request();

	public:
		enum Request {
			NONE,
			REPLACE_DATA,
			REALLOCATE,
			FREE_RESOURCE,
			FAIL_UPLOAD
		};
		enum CallbackPoint {
			DURING_PREPARE,
			DURING_UPLOAD
		};
		void set_storage(FixedFunctionTextureStorage &p_storage) { _storage = &p_storage; }
		void arm(const Request p_request, const CallbackPoint p_point, const RID p_texture, const Ref<Image> &p_image = Ref<Image>());
		void arm_failure(const Error p_error);
		int get_creations() const { return _creations; }
		Error get_callback_error() const { return _callback_error; }
		Error get_nested_error() const { return _nested_error; }
		Error initialize(void *const p_window, const uint32_t p_width, const uint32_t p_height, const bool p_vsync) override;
		Error finalize() override;
		Error resize(const uint32_t p_width, const uint32_t p_height) override;
		Error set_use_vsync(const bool p_enabled) override;
		Error prepare_resources() override;
		const FFCapabilities &get_capabilities() const override;
		uint32_t get_width() const override;
		uint32_t get_height() const override;
		uint32_t get_target_width() const override;
		uint32_t get_target_height() const override;
		bool supports_compressed_texture(const Image::Format p_format) const override;
		Error texture_create(const Ref<Image> &p_image, RID &r_texture, const bool p_allow_during_frame = false) override;
		Error texture_create_render_target(const uint32_t p_width, const uint32_t p_height, RID &r_texture, const bool p_transparent = false) override;
		bool texture_is_render_target_ready(const RID p_texture) const override;
		Error texture_free(const RID p_texture) override;
		Error begin_frame(const uint32_t p_clear_color, const RID p_target = RID(), bool p_clear = true, const bool p_use_depth = false) override;
		Error clear_color(const uint32_t p_color) override;
		Error clear_depth(const float p_depth = 1.0f) override;
		Error draw_triangles(const FixedFunctionVertex *p_vertices, uint32_t p_count, const CameraMatrix &p_projection, const RID p_texture = RID(), const FFDrawParameters &p_state = FFDrawParameters()) override;
		Error end_frame(const bool p_present = true, const bool p_discard = false) override;
		Error read_frame(uint32_t *const r_pixels, const size_t p_count) override;
		FFDevice(FixedFunctionGraphicsDevice &p_delegate);
	};

	static Ref<Image> _make_image(const int p_size, const Color &p_color);
	static Ref<Image> _make_patch();
	static bool _check_snapshot(FixedFunctionTextureStorage &p_storage, const RID p_texture, const uint32_t *const p_expected);
	static bool _render_and_check(FixedFunctionRenderContext &p_context, FixedFunctionRenderTargetManager &p_manager, const RID p_texture, const uint32_t *const p_expected, std::vector<uint32_t> &r_pixels);
	static bool _test_reentrant_requests(FFDevice &p_device, FixedFunctionRenderContext &p_context, FixedFunctionRenderTargetManager &p_manager, std::vector<uint32_t> &r_pixels);
	static bool _test_first_upload(FFDevice &p_device, FixedFunctionRenderContext &p_context, FixedFunctionRenderTargetManager &p_manager, std::vector<uint32_t> &r_pixels);
	static bool _test_distance_field(FFDevice &p_device, FixedFunctionRenderContext &p_context, FixedFunctionRenderTargetManager &p_manager, std::vector<uint32_t> &r_pixels);

public:
	enum {
		CAPTURE_WIDTH = 128,
		CAPTURE_HEIGHT = 96
	};
	static bool test(FixedFunctionGraphicsDevice &p_device, void *const p_window, std::vector<uint32_t> &r_pixels);
};

#endif // TEST_FIXED_FUNCTION_DEFERRED_TEXTURES_H
