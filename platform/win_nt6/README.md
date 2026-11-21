# Windows NT 6.1+ platform

This Godot platform code targets Windows 7, 8, 8.1, 10, and Server 2008 R2 and later. Essentially, Windows from the 2010s decade. It will also run on later versions of Windows, tested on Windows 11.

arm32 templates require Windows 8 or later; arm64 templates require Windows 10 or later. Select the matching architecture and custom template in the export preset.

`win_nt6` builds GDScript export templates and native editors for x86_32, x86_64, arm32, and arm64. It uses the [shared NT implementation](../../drivers/win_legacy/nt/README.md), with one native window and embedded dialogs. Templates have been tested on Windows 7 SP1 and Windows 11.

## Building and exporting

For x86 (any bitness), MinGW with MSVCRT and POSIX threads is recommended for compatibility with old Windows. MSVC builds are also supported.

```powershell
scons platform=win_nt6 target=template_release arch=x86_32 use_mingw=yes mingw_prefix=C:/toolchains/mingw32
```

Arm builds require LLVM-MinGW. arm32 defaults to Windows 8 (`target_win_version=0x0602`); use the MSVCRT runtime for that baseline. arm64 defaults to Windows 10 (`target_win_version=0x0A00`). Set `MINGW_LLVM_ARM32_PREFIX` or `MINGW_LLVM_ARM64_PREFIX` to the toolchain root, then build with `arch=arm32` or `arch=arm64`; `use_llvm=yes` is selected automatically. Windows RT requires an environment that permits native arm32 desktop applications. Cross-compilation and system-import audits do not replace testing on an RT device.

Use `target=template_debug` for a debug template or `target=editor` for an editor. Select matching custom templates in the **Windows 7/8/8.1/10** export preset. Windowed builds include a `.console.exe` companion for console input and logs.

## Rendering

Compatibility (OpenGL 3.3) and [Fixed Function](../../drivers/fixed_function/README.md) are enabled by default on x86 and arm64. Select `gl_compatibility` or `fixed_function` as the rendering method. Compatibility can fall back to an available Fixed Function backend on the main rendering thread. Separate-thread rendering is available only with Compatibility.

D3D9 is enabled by default on every architecture, and OpenGL1 on x86 and arm64; D3D7 and D3D3 Software are optional x86_32 backends. For a dedicated headless build, use `opengl3=no d3d7=no d3d9=no opengl1=no d3d3_software=no`.

arm32 defaults to Fixed Function with native D3D9 because Windows RT has no system OpenGL implementation. Compatibility and OpenGL1 require a compatible graphics implementation.

See the [shared display limitations](../../drivers/win_legacy/nt/display/README.md) for window and input restrictions.

## License

The entire contents of this `win_nt6` folder is released into the public domain, licensed under The Unlicense.

Usage of this `win_nt6` code also requires agreeing to Godot's MIT License, Godot's other third-party licenses, and the Microsoft Software License Terms.
