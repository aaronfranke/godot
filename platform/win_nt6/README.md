# Windows NT 6.1+ platform

This Godot platform code targets Windows 7, 8, 8.1, 10, and Server 2008 R2 and later. Essentially, Windows from the 2010s decade. It will also run on later versions of Windows, tested on Windows 11.

arm32 templates require Windows 8 or later; arm64 templates require Windows 10 or later. For ARM exports, select a matching custom template and disable **64 Bits** for arm32 or enable it for arm64.

Targets fully patched Windows. Builds x86_32, x86_64, arm32, and arm64 export templates and editors over the [shared NT drivers](../../drivers/win_legacy/nt).

For x86 (any bitness), MSVCRT/POSIX MinGW is recommended for compatibility with old Windows; MSVC is also supported.

```powershell
scons platform=win_nt6 tools=no target=release bits=64 use_mingw=yes mingw_prefix=C:/toolchains/mingw64
```

Arm builds require LLVM-MinGW. arm32 defaults to Windows 8 (`target_win_version=0x0602`); use the MSVCRT runtime for that baseline. arm64 defaults to Windows 10 (`target_win_version=0x0A00`). Set `MINGW_LLVM_ARM32_PREFIX` or `MINGW_LLVM_ARM64_PREFIX` to the toolchain root, then use `arch=arm32` or `arch=arm64`; bitness and `use_llvm=yes` are resolved automatically. An explicitly conflicting `bits=` value is rejected. Windows RT must permit native arm32 desktop applications. Arm execution and graphics require target-device testing.

Use `target=release_debug` for debug templates, or `tools=yes target=release_debug` for an editor. Select matching templates in the **Windows 7/8/8.1/10** export preset. For Arm exports, select a matching custom template and set **64 Bits** off for arm32 or on for arm64. EXE and ZIP exports support PCKs, console wrappers, and optional native icon/version resource editing on Windows editor hosts.

Godot 3.x's GLES2/GLES3 and [Fixed Function](../../drivers/fixed_function/README.md) are enabled by default on x86 and arm64. Select `GLES2`, `GLES3`, `D3D9` or `OpenGL1` through `--video-driver`. GLES3 can fall back to GLES2 using the existing project setting; Fixed Function can fall back among available backends. Separate-thread rendering is available only with GLES.

D3D7 and D3D3 Software are optional x86_32 backends. For a dedicated headless build, use `opengl3=no d3d7=no d3d9=no opengl1=no d3d3_software=no`.

arm32 defaults to Fixed Function with native D3D9 because Windows RT has no system OpenGL implementation. GLES and OpenGL1 require a compatible graphics implementation.

## License

The entire contents of this `win_nt6` folder is released into the public domain, licensed under The Unlicense.

Usage of this code also requires agreeing to Godot's MIT License, Godot's other third-party licenses, and the Microsoft Software License Terms.
