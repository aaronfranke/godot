#ifndef TEST_FIXED_FUNCTION_DEPTH_H
#define TEST_FIXED_FUNCTION_DEPTH_H

#include "drivers/fixed_function/core/render_context.h"

#include <vector>

class TestFixedFunctionDepth {
	static Error _draw(FixedFunctionGraphicsDevice &p_device, uint32_t p_color, float p_z, const FixedFunctionGraphicsDevice::FFDrawParameters &p_state, const RID p_texture = RID(), const CameraMatrix &p_projection = CameraMatrix());
	static bool _finish(FixedFunctionRenderContext &p_context, std::vector<uint32_t> &r_pixels, const uint32_t p_left, const uint32_t p_right);
	static bool _test_targets(FixedFunctionRenderContext &p_context, std::vector<uint32_t> &r_pixels, const bool p_preserves_targets_on_resize);

public:
	enum {
		CAPTURE_WIDTH = 128,
		CAPTURE_HEIGHT = 96
	};
	static bool test(FixedFunctionGraphicsDevice &p_device, void *const p_window, std::vector<uint32_t> &r_pixels, const bool p_preserves_targets_on_resize = false);
};

#endif // TEST_FIXED_FUNCTION_DEPTH_H
