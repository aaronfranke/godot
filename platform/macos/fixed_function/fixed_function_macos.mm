#include "fixed_function_macos.h"

#include "core/os/os.h"
#include "drivers/fixed_function/renderer_compositor_fixed_function.h"
#include "drivers/opengl1/graphics_device_opengl1.h"

#include "platform/macos/gl_manager_macos_legacy.h"

#include <dlfcn.h>

GODOT_PUSH_IGNORE_DEPRECATION()

class FixedFunctionMacOS::Context : public FixedFunctionOpenGL1Context {
	GLManagerLegacy_MacOS _manager{ true };
	NSOpenGLContext *_context = nil;
	CGLContextObj _previous_context = nullptr;
	int _current_count = 0;
	Size2i _initial_size;
	bool _vsync;

public:
	Context(const Size2i &p_size, const bool p_vsync) :
			_initial_size(p_size),
			_vsync(p_vsync) {}

	Error initialize(void *const p_view) override {
		Error error = _manager.initialize();
		if (error != OK) {
			return error;
		}
		error = _manager.window_create(DisplayServerEnums::MAIN_WINDOW_ID, (__bridge id)p_view, _initial_size.width, _initial_size.height);
		if (error != OK) {
			return error;
		}
		_context = _manager.get_context(DisplayServerEnums::MAIN_WINDOW_ID);
		resize(_initial_size);
		set_use_vsync(_vsync);
		return OK;
	}

	Error make_current() override {
		ERR_FAIL_NULL_V(_context, ERR_UNCONFIGURED);
		if (_current_count == 0) {
			const CGLContextObj previous = CGLGetCurrentContext();
			const CGLContextObj context = [_context CGLContextObj];
			if (previous != context && CGLSetCurrentContext(context) != kCGLNoError) {
				return FAILED;
			}
			_previous_context = previous;
		}
		_current_count++;
		return OK;
	}

	Error release_current() override {
		ERR_FAIL_COND_V(_current_count == 0, ERR_BUG);
		if (--_current_count == 0) {
			const CGLContextObj previous = _previous_context;
			_previous_context = nullptr;
			if (CGLGetCurrentContext() != previous && CGLSetCurrentContext(previous) != kCGLNoError) {
				return FAILED;
			}
		}
		return OK;
	}

	ProcAddress get_proc_address(const char *const p_name) const override {
		return reinterpret_cast<ProcAddress>(dlsym(RTLD_DEFAULT, p_name));
	}

	Error present() override {
		[_context flushBuffer];
		return OK;
	}

	Error finalize() override {
		ERR_FAIL_COND_V(_current_count != 0, ERR_BUSY);
		if (_context) {
			if (CGLGetCurrentContext() == [_context CGLContextObj] && CGLSetCurrentContext(nullptr) != kCGLNoError) {
				return FAILED;
			}
			[_context clearDrawable];
			_manager.window_destroy(DisplayServerEnums::MAIN_WINDOW_ID);
			_context = nil;
		}
		return OK;
	}

	void resize(const Size2i &p_size) {
		if (p_size.width > 0 && p_size.height > 0) {
			_manager.window_resize(DisplayServerEnums::MAIN_WINDOW_ID, p_size.width, p_size.height);
		}
	}

	void set_use_vsync(const bool p_enabled) {
		_vsync = p_enabled;
		const GLint swap_interval = p_enabled ? 1 : 0;
		[_context setValues:&swap_interval forParameter:NSOpenGLContextParameterSwapInterval];
	}

	bool is_using_vsync() const { return _vsync; }
	int64_t get_context_handle() const { return reinterpret_cast<intptr_t>((__bridge void *)_context); }
};

GODOT_POP_IGNORE_DEPRECATION()

class FixedFunctionMacOS::Compositor : public RendererCompositorFixedFunction {
	static Compositor *_pending;

	static RendererCompositor *_take() {
		Compositor *const compositor = _pending;
		_pending = nullptr;
		return compositor;
	}

public:
	using RendererCompositorFixedFunction::RendererCompositorFixedFunction;

	void initialize() override {
		if (!is_initialized()) {
			RendererCompositorFixedFunction::initialize();
		}
	}

	void bind() {
		_pending = this;
		make_current(_take);
	}

	static void unbind() {
		if (_pending) {
			memdelete(_pending);
			_pending = nullptr;
		}
		if (_create_func == _take) {
			_create_func = nullptr;
		}
	}
};

FixedFunctionMacOS::Compositor *FixedFunctionMacOS::Compositor::_pending = nullptr;

Error FixedFunctionMacOS::install(void *const p_view, const Size2i &p_size, const bool p_vsync) {
	ERR_FAIL_COND_V(_device || RendererCompositor::get_singleton(), ERR_ALREADY_IN_USE);
	uint8_t features = FixedFunctionGraphicsDeviceOpenGL1::FEATURE_ALL;
	if (OS::get_singleton()->get_cmdline_user_args().find("--opengl1-disable-npot")) {
		features &= ~FixedFunctionGraphicsDeviceOpenGL1::FEATURE_NPOT_TEXTURE;
	}
	_context = memnew(Context(p_size, p_vsync));
	_device = memnew(FixedFunctionGraphicsDeviceOpenGL1(*_context, features));
	Compositor *const compositor = memnew(Compositor(*_device, p_view, p_size.width, p_size.height, p_vsync));
	compositor->initialize();
	const Error error = compositor->get_last_error();
	if (error != OK) {
		memdelete(compositor);
		return error;
	}
	compositor->bind();
	return OK;
}

void FixedFunctionMacOS::resize(const Size2i &p_size) {
	RendererCompositorFixedFunction *const compositor = RendererCompositorFixedFunction::get_singleton();
	if (compositor && compositor->is_initialized()) {
		ERR_FAIL_COND_MSG(compositor->resize(p_size.width, p_size.height) != OK, "Could not resize the Fixed Function backbuffer.");
		_context->resize(p_size);
	}
}

void FixedFunctionMacOS::set_use_vsync(const bool p_enabled) {
	_context->set_use_vsync(p_enabled);
}

bool FixedFunctionMacOS::is_using_vsync() const {
	return _context->is_using_vsync();
}

int64_t FixedFunctionMacOS::get_context_handle() const {
	return _context->get_context_handle();
}

FixedFunctionMacOS::~FixedFunctionMacOS() {
	if (_device) {
		Compositor::unbind();
		memdelete(_device);
		memdelete(_context);
	}
}
