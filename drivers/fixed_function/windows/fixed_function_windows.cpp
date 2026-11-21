#include "fixed_function_windows.h"

#include "core/os/os.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif // WIN32_LEAN_AND_MEAN
#include <windows.h>

#ifdef D3D9_ENABLED
#include "drivers/d3d9/graphics_device_d3d9_factory.h"
#endif // D3D9_ENABLED
#ifdef D3D7_ENABLED
#include "drivers/d3d7/graphics_device_d3d7_factory.h"
#endif // D3D7_ENABLED
#ifdef OPENGL1_ENABLED
#include "drivers/opengl1/windows/graphics_device_opengl1_factory.h"
#endif // OPENGL1_ENABLED
#ifdef D3D3_SOFTWARE_ENABLED
#include "drivers/d3d3_software/graphics_device_d3d3_software_factory.h"
#endif // D3D3_SOFTWARE_ENABLED

// Compiled factories, independent of runtime preference and editor display order.
const FixedFunctionWindows::FFDriver FixedFunctionWindows::DRIVERS[] = {
#ifdef D3D9_ENABLED
	{ FixedFunctionGraphicsDeviceD3D9Factory::create, FixedFunctionWindowsDriverSelection::DRIVER_D3D9 },
#endif // D3D9_ENABLED
#ifdef D3D7_ENABLED
	{ FixedFunctionGraphicsDeviceD3D7Factory::create, FixedFunctionWindowsDriverSelection::DRIVER_D3D7 },
#endif // D3D7_ENABLED
#ifdef OPENGL1_ENABLED
	{ FixedFunctionGraphicsDeviceOpenGL1Factory::create, FixedFunctionWindowsDriverSelection::DRIVER_OPENGL1 },
#endif // OPENGL1_ENABLED
#ifdef D3D3_SOFTWARE_ENABLED
	{ FixedFunctionGraphicsDeviceD3D3SoftwareFactory::create, FixedFunctionWindowsDriverSelection::DRIVER_D3D3_SOFTWARE },
#endif // D3D3_SOFTWARE_ENABLED
	{ nullptr, FixedFunctionWindowsDriverSelection::DRIVER_MAX },
};

FixedFunctionWindows *FixedFunctionWindows::FFRoot::_binding = nullptr;

int FixedFunctionWindows::get_driver_count() {
	return sizeof(DRIVERS) / sizeof(DRIVERS[0]) - 1;
}

const char *FixedFunctionWindows::get_driver_name(const int p_driver) {
	ERR_FAIL_INDEX_V(p_driver, get_driver_count(), "");
	return FixedFunctionWindowsDriverSelection::get_driver_name(DRIVERS[p_driver].id);
}

Vector<String> FixedFunctionWindows::get_fallback_drivers(const String &p_requested, const bool p_requested_first) {
	unsigned int compiled_mask = 0;
	FixedFunctionWindowsDriverSelection::Driver requested = FixedFunctionWindowsDriverSelection::DRIVER_MAX;
	for (int i = 0; i < get_driver_count(); ++i) {
		compiled_mask |= 1u << DRIVERS[i].id;
		if (p_requested_first && p_requested == get_driver_name(i)) {
			requested = DRIVERS[i].id;
		}
	}
	FixedFunctionWindowsDriverSelection::Driver candidates[FixedFunctionWindowsDriverSelection::DRIVER_MAX];
	const int count = FixedFunctionWindowsDriverSelection::get_candidates(FixedFunctionWindowsDriverSelection::get_host(), compiled_mask, requested, candidates);
	Vector<String> drivers;
	for (int i = 0; i < count; ++i) {
		drivers.push_back(FixedFunctionWindowsDriverSelection::get_driver_name(candidates[i]));
	}
	return drivers;
}

Vector<String> FixedFunctionWindows::get_rendering_drivers() {
	Vector<String> drivers = get_fallback_drivers(String());
	const FixedFunctionWindowsDriverSelection::Host host = FixedFunctionWindowsDriverSelection::get_host();
	for (int i = 0; i < get_driver_count(); ++i) {
		// D3D9 is exposed as an explicit choice on 9x, outside its automatic chain.
		const String name = get_driver_name(i);
		if (FixedFunctionWindowsDriverSelection::is_supported(host, DRIVERS[i].id) && !drivers.has(name)) {
			drivers.push_back(name);
		}
	}
	return drivers;
}

void FixedFunctionWindows::report_driver_fallback(const String &p_requested, const String &p_actual) {
	if (p_requested != p_actual) {
		OS::get_singleton()->set_current_rendering_method("fixed_function", OS::RENDERING_SOURCE_FALLBACK);
		OS::get_singleton()->set_current_rendering_driver_name(p_actual, OS::RENDERING_SOURCE_FALLBACK);
		WARN_PRINT(vformat("Falling back from rendering driver '%s' to Fixed Function '%s' for this run.", p_requested, p_actual));
	}
}

bool FixedFunctionWindows::defer_main_window_only_driver(Vector<String> &r_drivers, const int p_index, const String &p_requested, const bool p_requested_first, const bool p_render_targets) {
	// Check only an initialized backend. Enumeration must not load OpenGL when
	// another rendering method is selected, which can conflict with its driver.
	ERR_FAIL_INDEX_V(p_index, r_drivers.size(), false);
	const String driver = r_drivers[p_index];
	if (driver == "opengl1" && !p_render_targets && !(p_requested_first && driver == p_requested) && p_index + 1 < r_drivers.size()) {
		// Recreate this limited backend only if every remaining candidate fails.
		// At the end of the queue it cannot defer itself a second time.
		r_drivers.push_back(driver);
		WARN_PRINT("OpenGL1 lacks framebuffer objects. Trying the remaining Fixed Function drivers before using main-window-only OpenGL1.");
		return true;
	}
	return false;
}

bool FixedFunctionWindows::supports_render_targets() const {
	return _device && _device->get_capabilities().render_target_opaque;
}

RendererCompositor *FixedFunctionWindows::FFRoot::_create() {
	ERR_FAIL_NULL_V(_binding, nullptr);
	_binding->_transferred = true;
	return _binding->_rasterizer;
}

Error FixedFunctionWindows::FFRoot::install(FixedFunctionWindows &p_owner) {
	if (_binding || RendererCompositor::get_singleton()) {
		return ERR_ALREADY_IN_USE;
	}
	_binding = &p_owner;
	make_current(_create);
	return OK;
}

void FixedFunctionWindows::FFRoot::uninstall(FixedFunctionWindows &p_owner) {
	if (_binding == &p_owner) {
		if (_create_func == _create) {
			_create_func = nullptr;
		}
		_binding = nullptr;
	}
}

FixedFunctionWindows::FFRoot::FFRoot(FixedFunctionWindows &p_owner) :
		RendererCompositorFixedFunction(*p_owner._device, p_owner._window, p_owner._size.width, p_owner._size.height, p_owner._use_vsync),
		_owner(p_owner) {
	_owner._rasterizer = this;
}

void FixedFunctionWindows::FFRoot::initialize() {
	if (!is_initialized()) {
		RendererCompositorFixedFunction::initialize();
	}
	// Window callbacks can queue a newer size/vsync while the device initializes.
	if (is_initialized() && get_last_error() == OK && resize(_owner._size.width, _owner._size.height) == OK) {
		set_use_vsync(_owner._use_vsync);
	}
}

FixedFunctionWindows::FFRoot::~FFRoot() {
	_owner._rasterizer = nullptr;
}

void FixedFunctionWindows::FFRoot::_wait_for_frame(const uint32_t p_remaining_usec) {
	// Windows rounds sub-millisecond sleeps up to 1 ms. Yield and recheck the deadline.
	if (p_remaining_usec < 1000) {
		Sleep(0);
		return;
	}
	RendererCompositorFixedFunction::_wait_for_frame(p_remaining_usec);
}

Error FixedFunctionWindows::install(const int p_driver, void *const p_window, const Size2i &p_size, const bool p_vsync) {
	ERR_FAIL_INDEX_V(p_driver, get_driver_count(), ERR_INVALID_PARAMETER);
	if (_device) {
		return ERR_ALREADY_IN_USE;
	}
	if (!p_window || p_size.width <= 0 || p_size.height <= 0) {
		return ERR_INVALID_PARAMETER;
	}
	_size = p_size;
	_window = p_window;
	_use_vsync = p_vsync;
	_device = DRIVERS[p_driver].create();
	if (!_device) {
		return ERR_CANT_CREATE;
	}
	Error error = FFRoot::install(*this);
	if (error == OK) {
		// Preflight before returning a DisplayServer; the RenderingServer later takes ownership.
		_rasterizer = memnew(FFRoot(*this));
		_rasterizer->initialize();
		error = _rasterizer->get_last_error();
		if (error != OK) {
			memdelete(_rasterizer);
			FFRoot::uninstall(*this);
		}
	}
	if (error != OK) {
		memdelete(_device);
		_device = nullptr;
	}
	return error;
}

Error FixedFunctionWindows::resize(const Size2i &p_size) {
	if (p_size.width < 0 || p_size.height < 0) {
		return ERR_INVALID_PARAMETER;
	}
	const Error error = _rasterizer && _rasterizer->is_initialized() ? _rasterizer->resize(p_size.width, p_size.height) : OK;
	if (error == OK) {
		_size = p_size;
	}
	return error;
}

void FixedFunctionWindows::notify_display_changed() {
	_device->notify_display_changed();
}

Error FixedFunctionWindows::set_use_vsync(const bool p_enabled) {
	const Error error = _rasterizer && _rasterizer->is_initialized() ? _rasterizer->set_use_vsync(p_enabled) : OK;
	if (error == OK) {
		_use_vsync = p_enabled;
	}
	return error;
}

Error FixedFunctionWindows::get_initialization_error() const {
	return _rasterizer ? _rasterizer->get_last_error() : ERR_UNCONFIGURED;
}

String FixedFunctionWindows::get_adapter_name() const {
	return _device ? _device->get_adapter_name() : String();
}

bool FixedFunctionWindows::should_render_directly_to_window() const {
	if (!_device) {
		return false;
	}
	const FixedFunctionGraphicsDevice::FFCapabilities &caps = _device->get_capabilities();
	return caps.render_direct_to_screen && (!caps.render_target_opaque || _device->prefers_direct_window_rendering());
}

Size2i FixedFunctionWindows::get_max_window_size(const bool p_include_decorations) const {
	const Size2i size = _device ? _device->get_max_window_size() : Size2i();
	if (!p_include_decorations || size == Size2i()) {
		return size;
	}
	const HWND window = static_cast<HWND>(_window);
	// Prefer the effective frame: a runtime/subclass can alter the non-client area.
	// Minimize/restore can report an icon-sized outer rectangle and an empty client
	// even after IsIconic clears. Such rectangles cannot measure the window frame.
	RECT outer, client;
	if (!IsIconic(window) && GetWindowRect(window, &outer) && GetClientRect(window, &client) && client.right > 0 && client.bottom > 0) {
		return size + Size2i(MAX(0L, outer.right - outer.left - client.right), MAX(0L, outer.bottom - outer.top - client.bottom));
	}
	RECT rect = { 0, 0, size.x, size.y };
	if (AdjustWindowRectEx(&rect, GetWindowLongPtr(window, GWL_STYLE), GetMenu(window) != nullptr, GetWindowLongPtr(window, GWL_EXSTYLE))) {
		return Size2i(rect.right - rect.left, rect.bottom - rect.top);
	}
	return size;
}

FixedFunctionWindows::FixedFunctionWindows() :
		_device(nullptr), _rasterizer(nullptr), _window(nullptr), _use_vsync(false), _transferred(false) {}

FixedFunctionWindows::~FixedFunctionWindows() {
	// The RenderingServer owns a transferred root and must be destroyed first.
	if (_rasterizer && !_transferred) {
		memdelete(_rasterizer);
	}
	ERR_FAIL_COND(_rasterizer);
	FFRoot::uninstall(*this);
	if (_device) {
		memdelete(_device);
	}
}
