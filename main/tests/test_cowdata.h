/**************************************************************************/
/*  test_cowdata.h                                                        */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#ifndef TEST_COWDATA_H
#define TEST_COWDATA_H

#include "core/os/main_loop.h"
#include "core/os/os.h"
#include "core/vector.h"

namespace TestCowData {

template <size_t Alignment>
struct alignas(Alignment) Item {
	uint32_t words[Alignment / sizeof(uint32_t)];
};

struct alignas(32) CountedItem {
	static int alive;
	uint32_t words[8] = {};
	CountedItem() { alive++; }
	CountedItem(const CountedItem &p_other) {
		alive++;
		for (int i = 0; i < 8; i++) {
			words[i] = p_other.words[i];
		}
	}
	~CountedItem() { alive--; }
};

inline int CountedItem::alive = 0;

template <class T>
bool exercise() {
	Vector<T> values;
	for (int count = 1; count <= 257; count = count * 2 + 1) {
		if (values.resize(count) != OK || uintptr_t(values.ptr()) % alignof(T) != 0) {
			return false;
		}
		for (int i = 0; i < count; i++) {
			for (size_t j = 0; j < sizeof(values[i].words) / sizeof(uint32_t); j++) {
				values.write[i].words[j] = i + j;
			}
		}
		Vector<T> shared = values;
		shared.write[0].words[0] = 999;
		if (uintptr_t(shared.ptr()) % alignof(T) != 0 || values[0].words[0] != 0 || shared[0].words[0] != 999) {
			return false;
		}
		if (shared.resize(1) != OK || uintptr_t(shared.ptr()) % alignof(T) != 0 || shared[0].words[0] != 999) {
			return false;
		}
		if (values.resize(1) != OK || uintptr_t(values.ptr()) % alignof(T) != 0 || values[0].words[0] != 0) {
			return false;
		}
		shared.clear();
		if (!shared.empty()) {
			return false;
		}
	}
	return true;
}

inline MainLoop *test() {
	const bool passed = exercise<Item<16>>() && exercise<Item<32>>() && exercise<Item<64>>() && exercise<CountedItem>() && CountedItem::alive == 0;
	OS::get_singleton()->print("CowData aligned allocation/grow/shrink/COW/destruction: %s\n", passed ? "PASS" : "FAIL");
	OS::get_singleton()->set_exit_code(passed ? 0 : 1);
	return nullptr;
}

} // namespace TestCowData

#endif // TEST_COWDATA_H
