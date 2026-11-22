#ifndef TEST_FIXED_FUNCTION_GRAPHICS_DEVICE_D3D7_H
#define TEST_FIXED_FUNCTION_GRAPHICS_DEVICE_D3D7_H

#include "core/list.h"
#include "core/os/main_loop.h"
#include "drivers/fixed_function/core/graphics_device.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif // WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <vector>

class FixedFunctionGraphicsDeviceD3D7;

class TestFixedFunctionGraphicsDeviceD3D7 {
	static const uint32_t CLEAR_COLOR = 0xff182430;
	static const FixedFunctionVertex TRIANGLE[3];

	static bool _render_and_read(FixedFunctionGraphicsDeviceD3D7 &p_device, const CameraMatrix &p_transform, std::vector<uint32_t> &r_pixels);
	static bool _is_clear_color(const uint32_t p_pixel);
	static bool _check_pixels(const std::vector<uint32_t> &p_pixels, const uint32_t p_width, const uint32_t p_height);
	static bool _save_frame(const String &p_path, const std::vector<uint32_t> &p_pixels, const uint32_t p_width, const uint32_t p_height);
	static DWORD WINAPI _wrong_thread(void *const p_device);
	static bool _test_depth16(const HWND p_window, const bool p_force_rgb);
	static bool _test_vertex_stream(const HWND p_window, const bool p_force_rgb);
	static bool _test_streamed_lighting(const HWND p_window, const bool p_force_rgb);
	static bool _test_geometry(const HWND p_window, const bool p_force_rgb);
	static bool _run_probe(const HWND p_window, const String &p_capture_path, const bool p_force_rgb);
	static LRESULT CALLBACK _window_proc(const HWND p_window, const UINT p_message, const WPARAM p_wparam, const LPARAM p_lparam);

public:
	static MainLoop *test(const List<String> &p_args);
};

#endif // TEST_FIXED_FUNCTION_GRAPHICS_DEVICE_D3D7_H
