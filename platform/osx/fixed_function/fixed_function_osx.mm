#include "fixed_function_osx.h"

#include "core/os/os.h"
#include "drivers/fixed_function/engine/rasterizer_fixed_function.h"
#ifdef OPENGL1_ENABLED
#include "drivers/opengl1/graphics_device_opengl1.h"

#import <AppKit/NSOpenGL.h>
#import <OpenGL/OpenGL.h>
#include <dlfcn.h>

class FixedFunctionOSX::Context : public FixedFunctionOpenGL1Context {
	NSOpenGLContext *_context = nil;
	CGLContextObj _previous_context = nullptr;
	int _current_count = 0;

public:
	Error initialize(void *const p_context) override {
		_context = [(NSOpenGLContext *)p_context retain];
		return _context ? OK : ERR_INVALID_PARAMETER;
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
		if (_context != nullptr) {
			if (CGLGetCurrentContext() == [_context CGLContextObj] && CGLSetCurrentContext(nullptr) != kCGLNoError) {
				return FAILED;
			}
			[_context clearDrawable];
			[_context release];
			_context = nil;
		}
		return OK;
	}
};

#endif // OPENGL1_ENABLED

class FixedFunctionOSX::RasterizerRoot : public RasterizerFixedFunction {
	FixedFunctionOSX &_owner;
	static RasterizerRoot *_pending;

	static Rasterizer *_take() {
		ERR_FAIL_NULL_V(_pending, nullptr);
		RasterizerRoot *const rasterizer = _pending;
		_pending = nullptr;
		return rasterizer;
	}

public:
	RasterizerRoot(FixedFunctionOSX &p_owner, void *const p_context, const Size2i &p_size, const bool p_vsync) :
			RasterizerFixedFunction(*p_owner._device, p_context, p_size.width, p_size.height, p_vsync),
			_owner(p_owner) {}

	void bind() {
		_pending = this;
		_create_func = _take;
	}

	static void unbind() {
		if (_create_func == _take) {
			_create_func = nullptr;
		}
	}

	void initialize() override {
		if (!is_initialized()) {
			RasterizerFixedFunction::initialize();
		}
	}

	~RasterizerRoot() override {
		if (_pending == this) {
			_pending = nullptr;
		}
		_owner._rasterizer = nullptr;
	}

	static bool is_pending(const RasterizerRoot *const p_rasterizer) { return _pending == p_rasterizer; }
};

FixedFunctionOSX::RasterizerRoot *FixedFunctionOSX::RasterizerRoot::_pending = nullptr;

#ifdef OPENGL1_ENABLED
Error FixedFunctionOSX::install(void *const p_context, const Size2i &p_size, const bool p_vsync) {
	ERR_FAIL_COND_V(_device || VisualServer::get_singleton() || RasterizerStorage::base_singleton, ERR_ALREADY_IN_USE);
	uint8_t features = FixedFunctionGraphicsDeviceOpenGL1::FEATURE_ALL;
	if (OS::get_singleton()->get_cmdline_args().find("--opengl1-disable-npot") != nullptr) {
		features &= ~FixedFunctionGraphicsDeviceOpenGL1::FEATURE_NPOT_TEXTURE;
	}
	_context = memnew(Context);
	_device = memnew(FixedFunctionGraphicsDeviceOpenGL1(*_context, features));
	_rasterizer = memnew(RasterizerRoot(*this, p_context, p_size, p_vsync));
	_rasterizer->initialize();
	const Error error = _rasterizer->get_last_error();
	if (error != OK) {
		memdelete(_rasterizer);
		return error;
	}
	_rasterizer->bind();
	return OK;
}

#endif // OPENGL1_ENABLED

void FixedFunctionOSX::resize(const Size2i &p_size) {
	if (_rasterizer != nullptr && _rasterizer->is_initialized()) {
		ERR_FAIL_COND_MSG(_rasterizer->resize(p_size.width, p_size.height) != OK, "Could not resize the Fixed Function backbuffer.");
	}
}

FixedFunctionOSX::~FixedFunctionOSX() {
	if (_rasterizer != nullptr && RasterizerRoot::is_pending(_rasterizer != nullptr)) {
		memdelete(_rasterizer);
	}
	ERR_FAIL_COND(_rasterizer);
	if (_device != nullptr) {
		RasterizerRoot::unbind();
		RasterizerStorage::base_singleton = nullptr;
		memdelete(_device);
#ifdef OPENGL1_ENABLED
		memdelete(_context);
#endif // OPENGL1_ENABLED
	}
}
