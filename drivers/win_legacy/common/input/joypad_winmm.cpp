#include "joypad_winmm.h"

#ifdef WIN_9X_ENABLED
#include "platform/win_9x/encoding_windows_9x.h"
#endif // WIN_9X_ENABLED

#include "core/input/input.h"
#include "core/os/os.h"

DWORD JoypadWinMM::_poll_flags(const WinMMCapabilities &p_caps) {
	DWORD flags = JOY_RETURNX | JOY_RETURNY | JOY_RETURNBUTTONS;
	if (p_caps.wCaps & JOYCAPS_HASZ) {
		flags |= JOY_RETURNZ;
	}
	if (p_caps.wCaps & JOYCAPS_HASR) {
		flags |= JOY_RETURNR;
	}
	if (p_caps.wCaps & JOYCAPS_HASU) {
		flags |= JOY_RETURNU;
	}
	if (p_caps.wCaps & JOYCAPS_HASV) {
		flags |= JOY_RETURNV;
	}
	if (p_caps.wCaps & JOYCAPS_HASPOV) {
		flags |= (p_caps.wCaps & JOYCAPS_POVCTS) ? JOY_RETURNPOVCTS : JOY_RETURNPOV;
	}
	return flags;
}

float JoypadWinMM::_normalize_axis(const DWORD p_value, const UINT p_min, const UINT p_max) {
	if (p_min >= p_max) {
		return 0.0f;
	}
	const double position = (double(p_value) - p_min) / (double(p_max) - p_min);
	return float(CLAMP(2.0 * position - 1.0, -1.0, 1.0));
}

BitField<HatMask> JoypadWinMM::_get_hat(const DWORD p_pov) {
	if (p_pov >= 36000) {
		return HatMask::CENTER;
	}
	constexpr int UP = int(HatMask::UP);
	constexpr int RIGHT = int(HatMask::RIGHT);
	constexpr int DOWN = int(HatMask::DOWN);
	constexpr int LEFT = int(HatMask::LEFT);
	constexpr int DIRECTIONS[] = { UP, UP | RIGHT, RIGHT, RIGHT | DOWN, DOWN, DOWN | LEFT, LEFT, LEFT | UP };
	return BitField<HatMask>(DIRECTIONS[((p_pov + 2250) / 4500) % 8]);
}

void JoypadWinMM::_submit(const Slot &p_slot, const JOYINFOEX *const p_state) {
	Input *input = Input::get_singleton();
	const WinMMCapabilities &caps = p_slot.caps;
	const JOYINFOEX neutral = {};
	const JOYINFOEX &state = p_state ? *p_state : neutral;
	const bool has_pov = caps.wCaps & JOYCAPS_HASPOV;
	for (UINT button = 0; button < MIN(caps.wNumButtons, 32u); ++button) {
		// Reserve the standard D-pad indices for the hat on devices that have one.
		const UINT index = has_pov && button >= UINT(JoyButton::DPAD_UP) ? button + 4 : button;
		input->joy_button(p_slot.device_id, JoyButton(index), (state.dwButtons & (DWORD(1) << button)) != 0);
	}
	if (has_pov) {
		input->joy_hat(p_slot.device_id, _get_hat(p_state ? state.dwPOV : JOY_POVCENTERED));
	}

	const DWORD flags[] = { JOY_RETURNX, JOY_RETURNY, JOY_RETURNZ, JOY_RETURNR, JOY_RETURNU, JOY_RETURNV };
	const UINT minimum[] = { caps.wXmin, caps.wYmin, caps.wZmin, caps.wRmin, caps.wUmin, caps.wVmin };
	const UINT maximum[] = { caps.wXmax, caps.wYmax, caps.wZmax, caps.wRmax, caps.wUmax, caps.wVmax };
	const DWORD values[] = { state.dwXpos, state.dwYpos, state.dwZpos, state.dwRpos, state.dwUpos, state.dwVpos };
	int axis = 0;
	for (int i = 0; i < 6; ++i) {
		if (p_slot.poll_flags & flags[i]) {
			const float value = p_state ? _normalize_axis(values[i], minimum[i], maximum[i]) : 0.0f;
			input->joy_axis(p_slot.device_id, JoyAxis(axis++), value);
		}
	}
}

void JoypadWinMM::_disconnect(Slot &r_slot) {
	Input::get_singleton()->joy_connection_changed(r_slot.device_id, false, String());
	r_slot.device_id = -1;
}

void JoypadWinMM::process() {
	const uint64_t now = OS::get_singleton()->get_ticks_usec();
	const bool scan = now >= _next_scan;
	UINT available_slots = 0;
	if (scan) {
		available_slots = MIN(joyGetNumDevs(), UINT(SLOT_COUNT));
		_next_scan = now + SCAN_INTERVAL_USEC;
	}
	for (UINT i = 0; i < SLOT_COUNT; ++i) {
		Slot &slot = _slots[i];
		if (slot.device_id < 0) {
			if (!scan || i >= available_slots) {
				continue;
			}
#ifdef WIN_9X_ENABLED
			const MMRESULT result = joyGetDevCapsA(i, &slot.caps, sizeof(slot.caps));
#else
			const MMRESULT result = joyGetDevCapsW(i, &slot.caps, sizeof(slot.caps));
#endif // WIN_9X_ENABLED
			if (result != JOYERR_NOERROR) {
				continue;
			}
			slot.poll_flags = _poll_flags(slot.caps);
		}

		JOYINFOEX state = {};
		state.dwSize = sizeof(state);
		state.dwFlags = slot.poll_flags;
		state.dwPOV = JOY_POVCENTERED;
		if (joyGetPosEx(i, &state) != JOYERR_NOERROR) {
			if (slot.device_id >= 0) {
				_disconnect(slot);
			}
			continue;
		}
		if (slot.device_id < 0) {
			Input *input = Input::get_singleton();
			slot.device_id = input->get_unused_joy_id();
			if (slot.device_id < 0) {
				continue;
			}
			slot.caps.szPname[MAXPNAMELEN - 1] = 0;
#ifdef WIN_9X_ENABLED
			const String name = Windows9xEncoding::decode(slot.caps.szPname);
#else
			const String name = String::utf16(reinterpret_cast<const char16_t *>(slot.caps.szPname));
#endif // WIN_9X_ENABLED
			input->joy_connection_changed(slot.device_id, true, name.is_empty() ? String("WinMM joystick") : name);
		}
		_submit(slot, &state);
	}
}

void JoypadWinMM::release_inputs() {
	for (const Slot &slot : _slots) {
		if (slot.device_id >= 0) {
			_submit(slot, nullptr);
		}
	}
}

JoypadWinMM::~JoypadWinMM() {
	if (Input::get_singleton()) {
		for (Slot &slot : _slots) {
			if (slot.device_id >= 0) {
				_disconnect(slot);
			}
		}
	}
}
