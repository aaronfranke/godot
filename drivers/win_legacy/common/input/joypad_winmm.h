#pragma once

#include "core/typedefs.h"

#include <windows.h>

#include <mmsystem.h>

class InputDefault;

class JoypadWinMM {
#ifdef WIN_9X_ENABLED
	typedef JOYCAPSA WinMMCapabilities;
#else
	typedef JOYCAPSW WinMMCapabilities;
#endif // WIN_9X_ENABLED
	enum { SLOT_COUNT = 16 };
	static constexpr uint64_t SCAN_INTERVAL_USEC = 500000;

	struct Slot {
		WinMMCapabilities caps = {};
		DWORD poll_flags = 0;
		int device_id = -1;
	};

	uint64_t _next_scan = 0;
	Slot _slots[SLOT_COUNT];
	bool _input_enabled = true;

	static DWORD _poll_flags(const WinMMCapabilities &p_caps);
	static float _normalize_axis(const DWORD p_value, const UINT p_min, const UINT p_max);
	static int _get_hat(const DWORD p_pov);
	static void _submit(InputDefault &p_input, const Slot &p_slot, const JOYINFOEX *const p_state);
	static void _disconnect(InputDefault &p_input, Slot &r_slot);

public:
	void process(InputDefault &p_input);
	void set_input_enabled(InputDefault &p_input, const bool p_enable);
	void close(InputDefault &p_input);
};
