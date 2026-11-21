#include "test_driver_selection_windows.h"

#include "drivers/fixed_function/windows/driver_selection_windows.h"

#include <stdio.h>
#include <string.h>

#define FF_POLICY_CHECK(m_condition) \
	do { \
		if (!(m_condition)) { \
			printf("Driver selection FAIL at %d: %s\n", __LINE__, #m_condition); \
			return false; \
		} \
	} while (false)

bool TestFixedFunctionWindowsDriverSelection::test() {
	typedef FixedFunctionWindowsDriverSelection Policy;
	typedef Policy::Driver Driver;
	const Driver expected_orders[][Policy::DRIVER_MAX] = {
		{ Policy::DRIVER_D3D7, Policy::DRIVER_OPENGL1, Policy::DRIVER_D3D3_SOFTWARE, Policy::DRIVER_MAX },
		{ Policy::DRIVER_OPENGL1, Policy::DRIVER_D3D3_SOFTWARE, Policy::DRIVER_MAX, Policy::DRIVER_MAX },
		{ Policy::DRIVER_D3D9, Policy::DRIVER_OPENGL1, Policy::DRIVER_D3D7, Policy::DRIVER_D3D3_SOFTWARE },
		{ Policy::DRIVER_D3D9, Policy::DRIVER_OPENGL1, Policy::DRIVER_MAX, Policy::DRIVER_MAX },
	};
	// All compiled subsets, each explicit API, and Automatic. In particular,
	// compiling only D3D9 on 9x must not cause Automatic to attempt D3D9.
	for (int host = Policy::HOST_WINDOWS_9X; host <= Policy::HOST_WINDOWS_64_BIT; ++host) {
		for (unsigned int mask = 0; mask < (1u << Policy::DRIVER_MAX); ++mask) {
			for (int request = 0; request <= Policy::DRIVER_MAX; ++request) {
				Driver actual[Policy::DRIVER_MAX];
				const int count = Policy::get_candidates(Policy::Host(host), mask, Driver(request), actual);
				FF_POLICY_CHECK(count >= 0 && count <= Policy::DRIVER_MAX);
				const bool explicit_supported = request < Policy::DRIVER_MAX &&
						(host != Policy::HOST_WINDOWS_NT4 || request == Policy::DRIVER_OPENGL1 || request == Policy::DRIVER_D3D3_SOFTWARE) &&
						(host != Policy::HOST_WINDOWS_64_BIT || request == Policy::DRIVER_D3D9 || request == Policy::DRIVER_OPENGL1);
				const bool explicit_first = explicit_supported && (mask & (1u << request));
				int index = 0;
				if (explicit_first) {
					FF_POLICY_CHECK(index < count && actual[index++] == request);
				}
				for (int i = 0; i < Policy::DRIVER_MAX; ++i) {
					const Driver expected = expected_orders[host][i];
					if (expected == Policy::DRIVER_MAX || !(mask & (1u << expected)) || (explicit_first && expected == request)) {
						continue;
					}
					FF_POLICY_CHECK(index < count && actual[index++] == expected);
				}
				FF_POLICY_CHECK(index == count);
			}
		}
	}
	FF_POLICY_CHECK(strcmp(Policy::get_driver_name(Policy::DRIVER_D3D9), "d3d9") == 0);
	FF_POLICY_CHECK(strcmp(Policy::get_driver_name(Policy::DRIVER_OPENGL1), "opengl1") == 0);
	FF_POLICY_CHECK(strcmp(Policy::get_driver_name(Policy::DRIVER_D3D7), "d3d7") == 0);
	FF_POLICY_CHECK(strcmp(Policy::get_driver_name(Policy::DRIVER_D3D3_SOFTWARE), "d3d3_software") == 0);
	return true;
}

#undef FF_POLICY_CHECK

#ifndef FIXED_FUNCTION_DRIVER_SELECTION_STANDALONE
#include "drivers/fixed_function/windows/fixed_function_windows.h"
#include "tests/test_macros.h"

TEST_FORCE_LINK(test_driver_selection_windows)

TEST_CASE("[FixedFunction][Windows] Runtime driver selection") {
	CHECK(TestFixedFunctionWindowsDriverSelection::test());
}

TEST_CASE("[FixedFunction][Windows] Runtime driver selection without framebuffer objects") {
	Vector<String> drivers;
	for (const char *const name : { "d3d9", "opengl1", "d3d7", "d3d3_software" }) {
		drivers.push_back(name);
	}
	CHECK_FALSE(FixedFunctionWindows::defer_main_window_only_driver(drivers, 1, "d3d9", false, true));
	CHECK(String(",").join(drivers) == "d3d9,opengl1,d3d7,d3d3_software");
	CHECK(FixedFunctionWindows::defer_main_window_only_driver(drivers, 1, "d3d9", false, false));
	CHECK(String(",").join(drivers) == "d3d9,opengl1,d3d7,d3d3_software,opengl1");
	CHECK_FALSE(FixedFunctionWindows::defer_main_window_only_driver(drivers, 4, "d3d9", false, false));
	CHECK(drivers.size() == 5);
	Vector<String> nt4;
	nt4.push_back("opengl1");
	nt4.push_back("d3d3_software");
	CHECK_FALSE(FixedFunctionWindows::defer_main_window_only_driver(nt4, 0, "opengl1", true, false));
	CHECK(FixedFunctionWindows::defer_main_window_only_driver(nt4, 0, "opengl1", false, false));
	CHECK(String(",").join(nt4) == "opengl1,d3d3_software,opengl1");
	Vector<String> win64;
	win64.push_back("d3d9");
	win64.push_back("opengl1");
	CHECK_FALSE(FixedFunctionWindows::defer_main_window_only_driver(win64, 1, "d3d9", false, false));
}
#endif // FIXED_FUNCTION_DRIVER_SELECTION_STANDALONE
