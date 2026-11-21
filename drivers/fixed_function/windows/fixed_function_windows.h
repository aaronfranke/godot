#pragma once

#include "drivers/fixed_function/renderer_compositor_fixed_function.h"
#include "drivers/fixed_function/windows/driver_selection_windows.h"

// Platform-owned device/factory binding. The shared renderer borrows its device.
class FixedFunctionWindows {
	class FFRoot : public RendererCompositorFixedFunction {
		FixedFunctionWindows &_owner;
		static FixedFunctionWindows *_binding;
		static RendererCompositor *_create();
		void _wait_for_frame(const uint32_t p_remaining_usec) override;

	public:
		FFRoot(FixedFunctionWindows &p_owner);
		static Error install(FixedFunctionWindows &p_owner);
		static void uninstall(FixedFunctionWindows &p_owner);
		void initialize() override;
		~FFRoot() override;
	};
	struct FFDriver {
		FixedFunctionGraphicsDevice *(*create)();
		FixedFunctionWindowsDriverSelection::Driver id;
	};
	static const FFDriver DRIVERS[];

	Size2i _size;
	FixedFunctionGraphicsDevice *_device;
	FFRoot *_rasterizer;
	void *_window;
	bool _use_vsync;
	bool _transferred;

	FixedFunctionWindows(const FixedFunctionWindows &);
	FixedFunctionWindows &operator=(const FixedFunctionWindows &);

public:
	static int get_driver_count();
	static const char *get_driver_name(const int p_driver);
	static Vector<String> get_rendering_drivers();
	static Vector<String> get_fallback_drivers(const String &p_requested, const bool p_requested_first = true);
	static void report_driver_fallback(const String &p_requested, const String &p_actual);
	static bool defer_main_window_only_driver(Vector<String> &r_drivers, const int p_index, const String &p_requested, const bool p_requested_first, const bool p_render_targets);
	bool supports_render_targets() const;
	Error install(const int p_driver, void *const p_window, const Size2i &p_size, const bool p_vsync);
	Error resize(const Size2i &p_size);
	void notify_display_changed();
	Error set_use_vsync(const bool p_enabled);
	Error get_initialization_error() const;
	String get_adapter_name() const;
	bool should_render_directly_to_window() const;
	Size2i get_max_window_size(const bool p_include_decorations = false) const;
	FixedFunctionWindows();
	~FixedFunctionWindows();
};
