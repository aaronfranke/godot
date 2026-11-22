#ifndef TEST_D3D7_RESOLUTION_POLICY_H
#define TEST_D3D7_RESOLUTION_POLICY_H

#include "drivers/d3d7/graphics_device_d3d7.h"

#include <vector>

class TestD3D7ResolutionPolicy {
	static std::vector<uint8_t> _fixture(const unsigned p_shift = 0);
	static void _branch(std::vector<uint8_t> &r_image, const unsigned p_offset, const unsigned p_destination);

public:
	static bool test();
	static bool test_device(FixedFunctionGraphicsDeviceD3D7 &p_device, const HWND p_window);
	static bool test_mode(const HWND p_window, const D3D7ResolutionPolicy::D3D7OversizeMode p_mode, const bool p_block_override, const bool p_force_rgb);
};

#endif // TEST_D3D7_RESOLUTION_POLICY_H
