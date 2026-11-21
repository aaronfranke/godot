# Compiling and building legacy Godot platforms

## What to know

You cannot target old Windows versions from modern MSVC, it's not supported. Instead, you must use MSYS2 and MinGW to run GCC or Clang/LLVM, which support targeting old Windows versions.

You cannot compile from an old Windows host, because it will not be able to run newer compilers, which means it cannot recognize modern C++ standards. You need to compile from a modern system, such as Windows 10 or 11, or from Linux.

You should compile from a 64-bit host. On a 32-bit host, there is not enough RAM available on such systems to run the linker. You will need at least 8 GB RAM on a 64-bit host in order to compile, anything less is likely to fail. This is not a hard limit, but strongly recommended. Even 8 GB may be tight.

## Setting up a Windows host

### Step 1: Install Godot Dependencies

If you haven't already, install the Godot build dependencies for Windows.

- Follow https://docs.godotengine.org/en/stable/engine_details/development/compiling/compiling_for_windows.html
- Visual Studio (2022+) is optional, but still recommended, since many things need MSVC.
- Python (3.11+): https://www.python.org/downloads/windows/
- SCons: `python -m pip install --upgrade scons`
- Zstandard: `python -m pip install zstandard`
- 7-Zip: https://www.7-zip.org/
- If you are on Windows 11, enable `sudo` in Settings.

---

### Step 2: Install MinGW Toolchains

Download these MinGW toolchains:

- GCC for x86_32 for old Windows: https://github.com/niXman/mingw-builds-binaries/releases/
  - Look at the latest release.
  - Download this file: `i686-{version}-release-posix-dwarf-msvcrt-rt_{version}.7z`
  - This targets x86_32 only, and is itself x86_32. It will run on x86_64 and arm64 hosts via emulation.
  - This is a reputable repo: `niXman` is directly referenced by MinGW as a toolchain provider.

- GCC for x86_64 for old Windows: https://github.com/brechtsanders/winlibs_mingw/releases/
  - Look at the latest release that has "**MSVCRT**" in the name, **NOT** "UCRT".
  - Download this file: `winlibs-x86_64-posix-seh-gcc-{version}-mingw-w64msvcrt-{version}.7z`
  - This targets x86_64 only, and is itself x86_64. It will run on arm64 hosts via emulation.
  - This is a reputable repo: `brechtsanders` is the maintainer of WinLibs, referenced by MinGW as a toolchain provider.

- Clang/LLVM: https://github.com/mstorsjo/llvm-mingw/releases/
  - Look at the latest release.
  - Download this file: `llvm-mingw-{YYYYMMDD}-msvcrt-x86_64.zip` (on both x86_64 and arm64 hosts)
  - Also download this file on arm64 hosts only: `llvm-mingw-{YYYYMMDD}-ucrt-aarch64.zip`
  - MinGW Clang/LLVM can target multiple architectures, but you should only use it for arm32 and arm64.
    - On x86_64 hosts, use the msvcrt toolchain for both arm32 and arm64.
    - On arm64 hosts, use the msvcrt toolchain for arm32 (via x86_64 emulation), and use the ucrt toolchain for arm64.
    - Do not use for x86_32 and x86_64. This toolchain targets Windows 7 or newer, and therefore won't work for compiling builds meant to run on older Windows. Also, "UCRT" is only for Windows 10 or newer. Use the GCC toolchains tailored for old Windows in order to compile for them.
  - This is a reputable repo: `mstorsjo` is LLVM's "MinGW support maintainer".

Extract the toolchains to a path without spaces, and take note of the paths. For example, `C:\Toolchains\`.

**IMPORTANT:** The installation path **MUST NOT** have spaces in it. Several of these will fail if there are spaces. If you have spaces in your path, move the toolchains to a path without spaces.

---

### Step 3: Toolchain Environment Variables

The legacy Godot compile targets recognize these MinGW environment variables. Here are the list of all recognized names, plus example values.

| Variable name (target)     | Variable value (path to toolchain)                | Notes                                |
| -------------------------- | ------------------------------------------------- | ------------------------------------ |
| `MINGW_GCC_X86_32_PREFIX`  | `C:\Toolchains\mingw32`                           | Ideal for old Windows.               |
| `MINGW_GCC_X86_64_PREFIX`  | `C:\Toolchains\mingw64`                           | Ideal for old Windows.               |
| `MINGW_LLVM_X86_32_PREFIX` | `C:\Toolchains\llvm-mingw-20261202-msvcrt-x86_64` | Not recommended to actually use.     |
| `MINGW_LLVM_X86_64_PREFIX` | `C:\Toolchains\llvm-mingw-20261202-msvcrt-x86_64` | Not recommended to actually use.     |
| `MINGW_LLVM_ARM32_PREFIX`  | `C:\Toolchains\llvm-mingw-20261202-msvcrt-x86_64` | For Windows RT 8/8.1/10.             |
| `MINGW_LLVM_ARM64_PREFIX`  | `C:\Toolchains\llvm-mingw-20261202-ucrt-aarch64`  | Use "msvcrt-x86_64" on x86_64 hosts. |

**NOTE:** If you are on an x86_64 host, use the "msvcrt-x86_64" path for "ARM64_PREFIX" as well. The path values in the table describe the correct configuration for arm64 hosts.

The environment variable names are for the *target architecture*. For the GCC ones, this matches the toolchain's own architecture. The LLVM path names, based on the toolchain files, describe the toolchain's own architecture.

Set these on your system, or change the paths if you installed MSYS2 elsewhere. To set environment variables on Windows:

1. Open Start.
2. Type "path".
3. Click on "Edit the system environment variables".
4. Click "Environment Variables..." at the bottom.
5. Under "System variables", click "New...".
6. Set the variable name and value.
7. Repeat steps 5 and 6 for each environment variable.

### Step 4: Other Environment Variables

- Set the `CLICOLOR_FORCE` environment variable to the value `1`.
  - This forces colors to always be shown, even when the terminal reports it does not support colors, such as in automated environments, background terminals, AI agent runs of compile commands, etc.
  - This avoids a full recompile between automated builds and manual builds. Godot treats terminal coloring as a cache-invalidating change.
  - This is recommended to be set system-wide, using the same steps as above, so that it is always set.

- Set the `BUILD_NAME` and `GODOT_VERSION_STATUS` variables, if you want to customize the version slug.
  - Changing `BUILD_NAME` will change the file names of build artifacts, separating them from other build names.
  - These are better suited to be set locally in build scripts, so that you don't change it for every build you make.
  - Optionally, just don't set these, to use the default values (empty strings, which use "unofficial" as the fallback build name in the version slug, and the version status depends on the source code).

---

## Setting up a Linux host

TODO

## Compiling

These are the important SCons arguments:

- Platform: `platform=win_nt6`, `platform=win_9x`, etc.
- Architecture: `arch=x86_32`, `arch=x86_64`, etc.
- MinGW: `use_mingw=yes` (always for legacy Windows builds).
- Only if compiling for arm32/arm64: `use_llvm=yes`
- Rendering APIs: Any of `d3d9=yes opengl1=yes d3d7=yes d3d3_software=yes`.
  - Available rendering APIs depend on the selected platform and architecture.
  - If unsure, just try enabling. The build system will error if it's unsupported.

Example commands:

- `scons use_mingw=yes platform=win_9x arch=x86_32 d3d9=yes opengl1=yes d3d7=yes d3d3_software=yes`
- `scons use_mingw=yes platform=win_nt5 arch=x86_64 d3d9=yes opengl1=yes`
- `scons use_mingw=yes platform=win_nt6 arch=arm32 use_llvm=yes d3d9=yes`
- `scons use_mingw=yes platform=win_nt6 arch=arm64 use_llvm=yes d3d9=yes`

Add these optionally as desired:

- Target: `target=template_debug` or `target=template_release` (default is editor).
- Optimized builds: `production=yes debug_paths_relative=yes redirect_build_objects=no`.
- Separate debug symbols: `debug_symbols=yes separate_debug_symbols=yes`.

For the legacy Windows platforms, you do not need to specify the MinGW prefix as long as the environment variables are set. If you want to build the modern `platform=windows`, you can specify `mingw_prefix=C:\Toolchains\...`.

Consider writing your own build scripts that wrap around SCons, and include the options you want.
