#include "test_driver_selection_windows.h"

#include "drivers/fixed_function/windows/driver_selection_windows.h"

#include <stdio.h>
#include <string.h>

#define FF_POLICY_CHECK(m_condition)                                             \
	do {                                                                         \
		if (!(m_condition)) {                                                    \
			printf("Driver selection FAIL at %d: %s\n", __LINE__, #m_condition); \
			return false;                                                        \
		}                                                                        \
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
#include "core/os/os.h"
#include "drivers/fixed_function/windows/fixed_function_windows.h"

MainLoop *TestFixedFunctionWindowsDriverSelection::test_main() {
	bool passed = test();
	Vector<String> drivers;
	drivers.push_back("D3D9");
	drivers.push_back("OpenGL1");
	drivers.push_back("D3D7");
	drivers.push_back("D3D3 Software");
	passed = passed && !FixedFunctionWindows::defer_main_window_only_driver(drivers, 1, "FixedFunction", true);
	passed = passed && !FixedFunctionWindows::defer_main_window_only_driver(drivers, 1, "OpenGL1", false);
	passed = passed && drivers.size() == 4;
	passed = passed && FixedFunctionWindows::defer_main_window_only_driver(drivers, 1, "FixedFunction", false);
	passed = passed && String(",").join(drivers) == "D3D9,OpenGL1,D3D7,D3D3 Software,OpenGL1";
	passed = passed && !FixedFunctionWindows::defer_main_window_only_driver(drivers, 4, "FixedFunction", false);
	Vector<String> nt4;
	nt4.push_back("OpenGL1");
	nt4.push_back("D3D3 Software");
	passed = passed && FixedFunctionWindows::defer_main_window_only_driver(nt4, 0, "FixedFunction", false);
	passed = passed && String(",").join(nt4) == "OpenGL1,D3D3 Software,OpenGL1";
	Vector<String> win64;
	win64.push_back("D3D9");
	win64.push_back("OpenGL1");
	passed = passed && !FixedFunctionWindows::defer_main_window_only_driver(win64, 1, "FixedFunction", false);
	// Automatic is selectable, but only concrete APIs have current-driver enum values.
	passed = passed && FixedFunctionWindows::find_driver("FixedFunction") == 0;
	passed = passed && FixedFunctionWindows::get_driver_enum_name(0) == nullptr;
	for (int i = 1; i < FixedFunctionWindows::get_driver_count(); i++) {
		passed = passed && FixedFunctionWindows::get_driver_enum_name(i) != nullptr;
	}
	printf("Fixed Function Windows driver selection: %s (320 policy combinations, FBO deferral, enum bindings)\n", passed ? "PASS" : "FAIL");
	OS::get_singleton()->set_exit_code(passed ? 0 : 1);
	return nullptr;
}
#endif // FIXED_FUNCTION_DRIVER_SELECTION_STANDALONE
