#pragma once

// Keep the policy independent of device creation so every Windows platform uses
// the same host-based order, and tests can cover OSes other than their own host.
// Bitness describes the executable; a 32-bit process retains its APIs under WOW64.
class FixedFunctionWindowsDriverSelection {
public:
	enum Host {
		HOST_WINDOWS_9X,
		HOST_WINDOWS_NT4,
		HOST_WINDOWS_NT5,
		HOST_WINDOWS_64_BIT,
	};
	enum Driver {
		DRIVER_D3D9,
		DRIVER_OPENGL1,
		DRIVER_D3D7,
		DRIVER_D3D3_SOFTWARE,
		DRIVER_MAX,
	};

	static Host get_host();
	static const char *get_driver_name(const Driver p_driver);
	static bool is_supported(const Host p_host, const Driver p_driver);
	// DRIVER_MAX means Automatic. A requested supported driver comes first.
	// Failures resume the host's default chain, without retrying that driver.
	static int get_candidates(const Host p_host, const unsigned int p_compiled_mask, const Driver p_requested, Driver (&r_drivers)[DRIVER_MAX]);
};
