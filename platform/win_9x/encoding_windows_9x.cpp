#include "encoding_windows_9x.h"

#include <windows.h>

Error Windows9xEncoding::encode(const String &p_text, CharString &r_native, const bool p_allow_lossy) {
	r_native = CharString();
	if (p_text.empty()) {
		return OK;
	}
	for (int i = 0; i < p_text.length(); ++i) {
		if (p_text[i] == 0) {
			return ERR_INVALID_DATA;
		}
	}
	const String &wide = p_text;
	if (wide.length() > INT32_MAX) {
		return ERR_INVALID_DATA;
	}
	const int length = int(wide.length());
	const wchar_t *const source = reinterpret_cast<const wchar_t *>(wide.c_str());
	BOOL substituted = FALSE;
	const UINT code_page = GetACP();
	// Windows 10/11 can use UTF-8 as ACP; that conversion rejects a substitution pointer.
	BOOL *const used_default = code_page == CP_UTF8 ? nullptr : &substituted;
	const int count = WideCharToMultiByte(code_page, 0, source, length, nullptr, 0, nullptr, used_default);
	if (count <= 0 || count == INT32_MAX || (!p_allow_lossy && substituted)) {
		return ERR_INVALID_DATA;
	}
	const Error error = r_native.resize(count + 1);
	if (error != OK) {
		return error;
	}
	const int written = WideCharToMultiByte(code_page, 0, source, length, r_native.ptrw(), count, nullptr, used_default);
	if (written != count || (!p_allow_lossy && substituted)) {
		r_native = CharString();
		return ERR_INVALID_DATA;
	}
	r_native.ptrw()[count] = '\0';
	// Win9x lacks a reliable no-best-fit conversion flag. Check the round trip for native paths.
	if (!p_allow_lossy && decode(r_native.get_data(), count) != p_text) {
		r_native = CharString();
		return ERR_INVALID_DATA;
	}
	return OK;
}

String Windows9xEncoding::decode(const char *const p_text, const int p_length, const uint32_t p_code_page) {
	if (p_text == nullptr || p_length == 0 || p_text[0] == '\0') {
		return {};
	}
	const int count = MultiByteToWideChar(p_code_page, 0, p_text, p_length, nullptr, 0);
	if (count <= 0 || count == INT32_MAX) {
		return {};
	}
	String wide;
	if (wide.resize(count + 1) != OK) {
		return {};
	}
	if (MultiByteToWideChar(p_code_page, 0, p_text, p_length, reinterpret_cast<wchar_t *>(wide.ptrw()), count) != count) {
		return {};
	}
	wide.ptrw()[count] = '\0';
	return String(wide.c_str(), p_length < 0 ? count - 1 : count);
}
