#ifndef FIXED_FUNCTION_OSX_H
#define FIXED_FUNCTION_OSX_H

#include "core/error_list.h"
#include "core/math/vector2.h"

class FixedFunctionGraphicsDevice;

class FixedFunctionOSX {
#ifdef OPENGL1_ENABLED
	class Context;
#endif // OPENGL1_ENABLED
	class RasterizerRoot;

#ifdef OPENGL1_ENABLED
	Context *_context = nullptr;
#endif // OPENGL1_ENABLED
	FixedFunctionGraphicsDevice *_device = nullptr;
	RasterizerRoot *_rasterizer = nullptr;

public:
#ifdef OPENGL1_ENABLED
	Error install(void *const p_context, const Size2i &p_size, const bool p_vsync);
#endif // OPENGL1_ENABLED
	void resize(const Size2i &p_size);

	~FixedFunctionOSX();
};

#endif // FIXED_FUNCTION_OSX_H
