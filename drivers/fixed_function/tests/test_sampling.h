#ifndef TEST_FIXED_FUNCTION_SAMPLING_H
#define TEST_FIXED_FUNCTION_SAMPLING_H

#include "drivers/fixed_function/core/render_context.h"

#include <vector>

class TestFixedFunctionSampling {
	static bool _supported(const FixedFunctionGraphicsDevice::FFCapabilities &p_caps, const uint8_t p_flags);
	static uint32_t _texel(const int p_x, const int p_y, const uint8_t p_flags);
	static uint32_t _sample(const real_t p_u, const real_t p_v, const uint8_t p_flags);
	static bool _color_matches(const uint32_t p_actual, const uint32_t p_expected);
	static Error _draw_quad(FixedFunctionGraphicsDevice &p_device, const RID p_texture, const FixedFunctionGraphicsDevice::FFDrawParameters &p_state, const bool p_minify = false);
	static bool _render_and_check(FixedFunctionRenderContext &p_context, FixedFunctionGraphicsDevice &p_device, const RID p_texture, std::vector<uint32_t> &r_pixels, const bool p_mirror = false);

public:
	enum {
		CAPTURE_WIDTH = 128,
		CAPTURE_HEIGHT = 96,
	};
	static bool test(FixedFunctionGraphicsDevice &p_device, void *const p_window, std::vector<uint32_t> &r_pixels);
};

#endif // TEST_FIXED_FUNCTION_SAMPLING_H
