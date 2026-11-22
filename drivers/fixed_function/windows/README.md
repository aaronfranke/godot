# Fixed Function Windows binding

This folder connects native windows to Fixed Function devices on modern and legacy Windows platforms.

Select `FixedFunction` (**Automatic**) to choose a compiled backend for the running Windows version. An explicit API choice is tried first when supported, then follows the same fallback chain. The saved project setting is preserved; `OS.get_video_driver_name(OS.get_current_video_driver())` reports the API that actually initialized.

| Running OS               | Automatic order                       |
| ------------------------ | ------------------------------------- |
| Native x86_64 executable | D3D9 → OpenGL1                        |
| Windows NT 5.x and newer | D3D9 → OpenGL1 → D3D7 → D3D3 Software |
| Windows NT 4             | OpenGL1 → D3D3 Software               |
| Windows 95/98/ME         | D3D7 → OpenGL1 → D3D3 Software        |

A 32-bit executable keeps its 32-bit choices on 64-bit Windows. D3D9 is an explicit opt-in on 9x. OpenGL1 without framebuffer objects is deferred behind the remaining backends unless explicitly selected. Godot's GLES renderers remain preferred when available and Fixed Function has not been selected.

This binding handles device initialization, resize, vsync, presentation, and cleanup. It uses opaque windows and main-thread rendering. D3D7 and D3D3 Software are x86_32 only.

The editor GUI and supported 2D/3D features use the shared renderer. See the [Fixed Function feature comparison](../README.md) for capabilities and limitations.

There is a debug test project under [`tests/project`](tests/project). See [its README](tests/project/README.md) for usage.

## License

The entire contents of this `drivers/fixed_function/windows` folder are released into the public domain under The Unlicense.

Usage of this code also requires agreeing to Godot's MIT License and Godot's other third-party licenses.
