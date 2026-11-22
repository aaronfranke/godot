#ifndef FIXED_FUNCTION_X11_H
#define FIXED_FUNCTION_X11_H

#include "core/error_list.h"
#include "core/math/vector2.h"

#include <X11/Xutil.h>

#undef CursorShape

#ifdef OPENGL1_ENABLED
class FixedFunctionGLXContext;
#endif // OPENGL1_ENABLED
class FixedFunctionGraphicsDevice;

class FixedFunctionX11 {
	class RasterizerRoot;

#ifdef OPENGL1_ENABLED
	FixedFunctionGLXContext *_context = nullptr;
#endif // OPENGL1_ENABLED
	FixedFunctionGraphicsDevice *_device = nullptr;
	RasterizerRoot *_rasterizer = nullptr;
	::Window _window = None;

public:
#ifdef OPENGL1_ENABLED
	explicit FixedFunctionX11(Display *const p_display);
#endif // OPENGL1_ENABLED
	~FixedFunctionX11();

#ifdef OPENGL1_ENABLED
	Error choose_visual(XVisualInfo &r_visual);
	Error install(const ::Window p_window, const Size2i &p_size, const bool p_vsync);
#endif // OPENGL1_ENABLED
	void resize(const Size2i &p_size);
#ifdef OPENGL1_ENABLED
	void set_use_vsync(const bool p_enabled);
	void *get_context_handle() const;
#endif // OPENGL1_ENABLED
};

#endif // FIXED_FUNCTION_X11_H
