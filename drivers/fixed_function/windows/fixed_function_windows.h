#ifndef FIXED_FUNCTION_WINDOWS_H
#define FIXED_FUNCTION_WINDOWS_H

#include "driver_selection_windows.h"
#include "drivers/fixed_function/engine/rasterizer_fixed_function.h"

// Windows device/factory binding. The shared renderer borrows its device.
class FixedFunctionWindows {
	class FFRoot : public RasterizerFixedFunction {
		FixedFunctionWindows &_owner;
		static FixedFunctionWindows *_binding;
		static Rasterizer *_create();
		void _wait_for_frame(const uint32_t p_remaining_usec) override;
		FFRoot(FixedFunctionWindows &p_owner);

	public:
		static Error install(FixedFunctionWindows &p_owner);
		static void uninstall(FixedFunctionWindows &p_owner);
		void initialize() override;
		~FFRoot() override;
	};
	struct FFDriver {
		const char *name;
		const char *enum_name;
		FixedFunctionGraphicsDevice *(*create)();
		FixedFunctionWindowsDriverSelection::Driver id;
	};
	static const FFDriver DRIVERS[];

	Size2i _size;
	FixedFunctionGraphicsDevice *_device;
	FFRoot *_rasterizer;
	void *_window;
	bool _use_vsync;

	FixedFunctionWindows(const FixedFunctionWindows &);
	FixedFunctionWindows &operator=(const FixedFunctionWindows &);

public:
	static int get_driver_count();
	static const char *get_driver_name(const int p_driver);
	static const char *get_driver_enum_name(const int p_driver);
	static int find_driver(const String &p_name);
	static bool is_driver_name(const String &p_name);
	static Vector<String> get_fallback_drivers(const String &p_requested);
	static bool defer_main_window_only_driver(Vector<String> &r_drivers, const int p_index, const String &p_requested, const bool p_render_targets);
	static void report_driver_fallback(const String &p_requested, const String &p_actual);
	bool supports_render_targets() const;
	Error install(const int p_driver, void *const p_window, const Size2i &p_size, const bool p_vsync);
	void uninstall();
	Error resize(const Size2i &p_size);
	void notify_display_changed();
	Error set_use_vsync(const bool p_enabled);
	Error get_initialization_error() const;
	String get_adapter_name() const;
	bool should_render_directly_to_window() const;
	Size2i get_max_window_size(const bool p_include_decorations = false) const;
	Size2i get_window_size(const Size2i &p_window_size) const;
	FixedFunctionWindows();
	~FixedFunctionWindows();
};

#endif // FIXED_FUNCTION_WINDOWS_H
