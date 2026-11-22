#ifndef TEST_FIXED_FUNCTION_TEXTURE_PARTIAL_UPDATES_H
#define TEST_FIXED_FUNCTION_TEXTURE_PARTIAL_UPDATES_H

#include "drivers/fixed_function/core/render_context.h"

#include <vector>

class TestFixedFunctionTexturePartialUpdates {
	enum {
		TEXTURE_SIZE = 8,
	};
	static Ref<Image> _make_image(const Image::Format p_format, const Color &p_color);
	static Ref<Image> _make_patch();
	static bool _check_snapshot(FixedFunctionTextureStorage &p_storage, const RID p_texture, const Image::Format p_format, const uint32_t *const p_expected);
	static bool _render_and_check(FixedFunctionRenderContext &p_context, const RID p_texture, const uint32_t *const p_expected, std::vector<uint32_t> &r_pixels);

public:
	enum {
		CAPTURE_WIDTH = 128,
		CAPTURE_HEIGHT = 96,
	};
	static bool test(FixedFunctionGraphicsDevice &p_device, void *const p_window, std::vector<uint32_t> &r_pixels);
};

#endif // TEST_FIXED_FUNCTION_TEXTURE_PARTIAL_UPDATES_H
