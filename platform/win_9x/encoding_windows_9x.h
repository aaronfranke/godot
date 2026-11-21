#pragma once

#include "core/string/ustring.h"

class Windows9xEncoding {
public:
	static Error encode(const String &p_text, CharString &r_native, const bool p_allow_lossy = false);
	static String decode(const char *const p_text, const int p_length = -1, const uint32_t p_code_page = 0);
};
