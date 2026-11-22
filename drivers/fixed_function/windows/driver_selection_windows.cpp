#include "driver_selection_windows.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif // WIN32_LEAN_AND_MEAN
#include <windows.h>

FixedFunctionWindowsDriverSelection::Host FixedFunctionWindowsDriverSelection::get_host() {
#ifdef _WIN64
	return HOST_WINDOWS_64_BIT;
#else
	const HMODULE kernel = GetModuleHandleA("kernel32.dll");
	// A 32-bit executable keeps its 32-bit API choices under WOW64 as well.
	// Prefer the NT version API over compatibility-mode version emulation.
	// Neither it nor the NTDLL module is a static dependency on Windows 9x.
	typedef LONG(WINAPI * NtVersionFunction)(OSVERSIONINFOW *);
	const HMODULE ntdll = GetModuleHandleA("ntdll.dll");
	const auto nt_version = ntdll ? reinterpret_cast<NtVersionFunction>(reinterpret_cast<void *>(GetProcAddress(ntdll, "RtlGetVersion"))) : nullptr;
	OSVERSIONINFOW nt_info = {};
	nt_info.dwOSVersionInfoSize = sizeof(nt_info);
	if (nt_version != nullptr && nt_version(&nt_info) == 0) {
		return nt_info.dwMajorVersion >= 5 ? HOST_WINDOWS_NT5 : HOST_WINDOWS_NT4;
	}
	// Resolve the deprecated native 9x API without requiring a newer SDK floor.
	typedef BOOL(WINAPI * GetVersionFunction)(OSVERSIONINFOA *);
	const auto get_version = reinterpret_cast<GetVersionFunction>(reinterpret_cast<void *>(GetProcAddress(kernel, "GetVersionExA")));
	OSVERSIONINFOA version = {};
	version.dwOSVersionInfoSize = sizeof(version);
	if (get_version == nullptr || !get_version(&version)) {
		return HOST_WINDOWS_NT4; // Conservative order if host detection fails.
	}
	if (version.dwPlatformId == VER_PLATFORM_WIN32_WINDOWS) {
		return HOST_WINDOWS_9X;
	}
	return version.dwMajorVersion >= 5 ? HOST_WINDOWS_NT5 : HOST_WINDOWS_NT4;
#endif // _WIN64
}

const char *FixedFunctionWindowsDriverSelection::get_driver_name(const Driver p_driver) {
	switch (p_driver) {
		case DRIVER_D3D9:
			return "d3d9";
		case DRIVER_OPENGL1:
			return "opengl1";
		case DRIVER_D3D7:
			return "d3d7";
		case DRIVER_D3D3_SOFTWARE:
			return "d3d3_software";
		default:
			return "";
	}
}

bool FixedFunctionWindowsDriverSelection::is_supported(const Host p_host, const Driver p_driver) {
	if (p_driver < 0 || p_driver >= DRIVER_MAX) {
		return false;
	}
	if (p_host == HOST_WINDOWS_64_BIT) {
		return p_driver == DRIVER_D3D9 || p_driver == DRIVER_OPENGL1;
	}
	if (p_host == HOST_WINDOWS_NT4) {
		return p_driver == DRIVER_OPENGL1 || p_driver == DRIVER_D3D3_SOFTWARE;
	}
	return true;
}

int FixedFunctionWindowsDriverSelection::get_candidates(const Host p_host, const unsigned int p_compiled_mask, const Driver p_requested, Driver (&r_drivers)[DRIVER_MAX]) {
	static const Driver NT5_ORDER[] = { DRIVER_D3D9, DRIVER_OPENGL1, DRIVER_D3D7, DRIVER_D3D3_SOFTWARE };
	static const Driver NT4_ORDER[] = { DRIVER_OPENGL1, DRIVER_D3D3_SOFTWARE };
	static const Driver WIN9X_ORDER[] = { DRIVER_D3D7, DRIVER_OPENGL1, DRIVER_D3D3_SOFTWARE };
	static const Driver WIN64_ORDER[] = { DRIVER_D3D9, DRIVER_OPENGL1 };
	const Driver *order = NT5_ORDER;
	int count = sizeof(NT5_ORDER) / sizeof(NT5_ORDER[0]);
	switch (p_host) {
		case HOST_WINDOWS_9X:
			order = WIN9X_ORDER;
			count = sizeof(WIN9X_ORDER) / sizeof(WIN9X_ORDER[0]);
			break;
		case HOST_WINDOWS_NT4:
			order = NT4_ORDER;
			count = sizeof(NT4_ORDER) / sizeof(NT4_ORDER[0]);
			break;
		case HOST_WINDOWS_64_BIT:
			order = WIN64_ORDER;
			count = sizeof(WIN64_ORDER) / sizeof(WIN64_ORDER[0]);
			break;
		default:
			break;
	}
	int written = 0;
	if (is_supported(p_host, p_requested) && (p_compiled_mask & (1u << p_requested))) {
		r_drivers[written++] = p_requested;
	}
	for (int i = 0; i < count; ++i) {
		const Driver driver = order[i];
		if ((p_compiled_mask & (1u << driver)) && (written == 0 || r_drivers[0] != driver)) {
			r_drivers[written++] = driver;
		}
	}
	return written;
}
