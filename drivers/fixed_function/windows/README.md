# Fixed Function Windows binding

This folder owns the Windows binding between native windows, graphics devices and the shared Fixed Function renderer, including driver defaults and fallback order. The modern and legacy Windows platforms share it.

Compiled backends expose `--rendering-method fixed_function --rendering-driver d3d9`, `d3d7`, `opengl1` or `d3d3_software`. Choose the backend through `rendering/fixed_function/driver` or the command line. This binding connects native windows to device initialization, resize, vsync, presentation and cleanup. It uses opaque windows, main-thread rendering and one native window with embedded subwindows. D3D7 and D3D3 Software are x86_32 only.

The default driver setting, `auto` (**Automatic**), follows the running OS rather than the build target:

| Execution environment            | Automatic order                       | Reasoning                                                             |
| -------------------------------- | ------------------------------------- | --------------------------------------------------------------------- |
| Native 64-bit executable         | D3D9 → OpenGL1                        | D3D7 and D3D3 are not available in 64-bit builds.                     |
| NT 5.x or later, including WOW64 | D3D9 → OpenGL1 → D3D7 → D3D3 Software | Prefer the most likely to succeed.                                    |
| Windows NT 4                     | OpenGL1 → D3D3 Software               | NT 4 does not support D3D7 or D3D9.                                   |
| Windows 95/98/ME                 | D3D7 → OpenGL1 → D3D3 Software        | Prefer older D3D7 on these oldest systems, but support explicit D3D9. |

Only compiled backends are attempted. An explicit API choice is tried first, followed by the host's automatic chain without duplicates. A 32-bit executable keeps the same API choices on 32-bit and 64-bit NT hosts. Failed attempts release their resources and native window before retrying. Fallback does not rewrite the project setting; query `RenderingServer.get_current_rendering_driver_name()` for the actual API.

These orders assume OpenGL1 has framebuffer objects (FBOs). Without them, automatic selection defers its main-window-only path until after the remaining backends. If those fail, OpenGL1 is initialized again as a limited fallback. On platforms supporting main-window-only rendering, explicit OpenGL1 selection can use that mode immediately.

This policy applies within Fixed Function. Godot's other rendering methods retain their normal preference.

The editor GUI and supported 2D/3D features use the shared renderer. See the [Fixed Function feature comparison](../README.md) for capabilities and limitations.

There is a debug test project under [`tests/project`](tests/project). See [its README](tests/project/README.md) for usage.

## License

The entire contents of this `drivers/fixed_function/windows` folder is released into the public domain, licensed under The Unlicense.

Usage of this code also requires agreeing to Godot's MIT License and Godot's other third-party licenses.
