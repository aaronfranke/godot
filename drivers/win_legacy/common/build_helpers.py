import os
import subprocess
import sys


def fail(message):
    print(f"ERROR: {message}", file=sys.stderr)
    sys.exit(255)


MINGW_TRIPLES = {
    "x86_32": "i686-w64-mingw32",
    "x86_64": "x86_64-w64-mingw32",
    "arm32": "armv7-w64-mingw32",
    "arm64": "aarch64-w64-mingw32",
}


def can_build_mingw(arches):
    """Report whether a MinGW toolchain for one of these targets may be available.

    Windows hosts can always build. Other hosts need a cross toolchain, which is
    validated fully during configuration; this only avoids listing a platform
    that has no chance of building. It must not run compiler executables.
    """
    if os.name == "nt":
        return True
    if os.name != "posix":
        return False
    import shutil

    from SCons.Script import ARGUMENTS

    if any(option in ARGUMENTS for option in ("mingw_prefix", "mingw_prefix_32", "mingw_prefix_64")):
        return True
    if os.environ.get("MINGW_PREFIX"):
        return True
    for arch in arches:
        for compiler in ("GCC", "LLVM"):
            if os.environ.get(f"MINGW_{compiler}_{arch.upper()}_PREFIX"):
                return True
        triple = MINGW_TRIPLES[arch]
        if shutil.which(f"{triple}-gcc") or shutil.which(f"{triple}-clang"):
            return True
    return False


def resolve_arch_bits(env):
    """Let an explicit architecture override platform bitness defaults."""
    from SCons.Script import ARGUMENTS

    arch = env["arch"]
    bits = {
        "x86_32": "32",
        "x86_64": "64",
        "arm32": "32",
        "arm64": "64",
        "ppc32": "32",
        "mips": "32",
        "alpha": "32",
        "ia64": "64",
    }.get(arch)
    if bits:
        if "bits" in ARGUMENTS and env["bits"] not in ("default", bits):
            fail(f"arch={arch} requires bits={bits}, not bits={env['bits']}.")
        env["bits"] = bits


def configure_mingw_tools(env, arch):
    """Select one complete MinGW toolchain before invoking any compiler probes."""
    from SCons.Script import ARGUMENTS

    validate_toolchain(env, arch)
    if env.get("win_legacy_mingw_tools"):
        env.PrependENVPath("PATH", env["win_legacy_mingw_bin"])
        env.Replace(**env["win_legacy_mingw_tools"])
        return
    triple = {
        "x86_32": "i686-w64-mingw32",
        "x86_64": "x86_64-w64-mingw32",
        "arm32": "armv7-w64-mingw32",
        "arm64": "aarch64-w64-mingw32",
    }[arch]
    llvm = env.get("use_llvm", False)
    compiler = "LLVM" if llvm else "GCC"
    variable = f"MINGW_{compiler}_{arch.upper()}_PREFIX"
    prefix_option = {"x86_32": "mingw_prefix_32", "x86_64": "mingw_prefix_64"}.get(arch, "")
    root = ""
    command_prefix = ""
    source = "PATH"
    # An explicitly empty command-line prefix deliberately requests PATH discovery.
    if "mingw_prefix" in ARGUMENTS:
        root = env["mingw_prefix"]
        source = "mingw_prefix"
    elif prefix_option in ARGUMENTS:
        command_prefix = env[prefix_option]
        source = prefix_option
    elif env.get("mingw_prefix"):
        root = env["mingw_prefix"]
        source = "mingw_prefix"
    elif os.environ.get(variable):
        root = os.environ[variable]
        source = variable
    elif os.environ.get("MINGW_PREFIX"):
        root = os.environ["MINGW_PREFIX"]
        source = "MINGW_PREFIX"
    elif env.get(prefix_option):
        # Godot 3 also accepts executable-name prefixes, distinct from root paths.
        command_prefix = env[prefix_option]
        source = prefix_option

    directory = None
    if root:
        directory = os.path.join(os.path.abspath(root), "bin")
        if not os.path.isdir(directory):
            fail(f"{source} must name a toolchain root containing bin, not bin itself: {root}")
    elif os.path.dirname(command_prefix):
        if command_prefix.endswith(("/", "\\")):
            command_prefix = os.path.join(os.path.abspath(command_prefix), "")
        else:
            command_prefix = os.path.abspath(command_prefix)
        directory = os.path.dirname(command_prefix)
        command_prefix = os.path.basename(command_prefix)

    names = {
        "CC": "gcc",
        "CXX": "g++",
        "AR": "gcc-ar",
        "RANLIB": "gcc-ranlib",
        "RC": "windres",
        "AS": "as",
        "LD": "ld",
        "OBJCOPY": "objcopy",
        "STRIP": "strip",
    }
    if llvm:
        names.update(
            CC="clang",
            CXX="clang++",
            AR="llvm-ar",
            RANLIB="llvm-ranlib",
            AS="clang",
            LD="ld.lld",
            OBJCOPY="llvm-objcopy",
            STRIP="llvm-strip",
        )
    tools = {}
    for key, name in names.items():
        candidates = [command_prefix + name] if command_prefix else [triple + "-" + name, name]
        for candidate in candidates:
            tool = env.WhereIs(candidate, path=directory) if directory else env.WhereIs(candidate)
            if tool:
                tools[key] = tool
                break
        if key not in tools:
            fail(
                f"Could not find {name} using {source}. Set mingw_prefix or {variable} to a complete {triple} {compiler} toolchain root."
            )
        if directory is None:
            # Keep compiler, binutils, and LTO-aware archive tools in one installation.
            directory = os.path.dirname(os.path.abspath(tools[key]))

    # A bad path or incomplete installation fails above without running a compiler.
    # Query the target only after all required tools have been found.
    env.PrependENVPath("PATH", directory)
    try:
        actual = subprocess.check_output(
            [tools["CXX"], "-dumpmachine"], env=env["ENV"], text=True, stderr=subprocess.STDOUT, timeout=15
        ).strip()
    except (OSError, subprocess.SubprocessError) as error:
        fail(f"Cannot query {tools['CXX']}: {error}. Check the toolchain's host architecture and runtime dependencies.")
    accepted_triples = [triple]
    if llvm:
        accepted_triples.append(triple.replace("mingw32", "windows-gnu"))
    if actual not in accepted_triples:
        fail(
            f"Expected a MinGW {compiler} compiler targeting {triple}, found {actual}. Correct {source} or set {variable}."
        )
    # SCons interpolates executable strings into shell commands. Use names through
    # the selected PATH so installation roots containing spaces stay intact.
    # Python post-link actions need absolute paths: they do not inherit the
    # construction environment's PATH when starting subprocesses on Windows.
    tools = {key: tool if key in ("OBJCOPY", "STRIP") else os.path.basename(tool) for key, tool in tools.items()}
    env.Replace(**tools)
    env["win_legacy_mingw_tools"] = tools
    env["win_legacy_mingw_bin"] = directory
    print(f"MinGW {compiler} ({arch}): {directory} (selected by {source})")


def link_crt_thread_atexit(env):
    """Prefer MinGW-w64's portable C++ thread_local destructor registration.

    Some GCC builds, including Debian's and Ubuntu's MinGW GCC 13, define
    __cxa_thread_atexit in libstdc++ with GetModuleHandleExW, which requires
    Windows XP. MinGW-w64's own definition only uses TLS and critical sections.
    GCC places libstdc++ before libmingw32, so list libmingw32 with the system
    libraries to resolve this symbol from the CRT first.
    """
    if not env.get("use_llvm", False):
        env.Append(LIBS=["mingw32"])


def validate_toolchain(env, arch):
    """Reject unsupported selections without invoking compiler executables."""
    from drivers.win_legacy.common import msvc_llvm

    if env.get("nt_compile_check", False) and arch not in msvc_llvm.TARGETS:
        fail("nt_compile_check is only available for experimental Microsoft-ABI LLVM architectures.")
    if arch in msvc_llvm.TARGETS:
        expected_platform = "win_nt5" if arch == "ia64" else "win_nt4"
        if env["platform"] != expected_platform:
            fail(f"Experimental {arch} requires platform={expected_platform}.")
        if env.get("use_mingw", True) or not env.get("use_llvm", False):
            fail(
                f"{arch} requires Microsoft-ABI LLVM: use use_mingw=no use_llvm=yes and MSVC_LLVM_{arch.upper()}_PREFIX."
            )
        return
    supported_arches = ("x86_32", "x86_64", "arm32", "arm64") if env["platform"] == "win_nt6" else ("x86_32", "x86_64")
    if arch not in supported_arches or (env["platform"] in ("win_9x", "win_nt4") and arch != "x86_32"):
        fail(f"{env['platform']} does not support architecture {arch}.")
    if env.get("arch") and env["arch"] != arch:
        fail(
            f"Requested arch={env['arch']} conflicts with the resolved {arch} target. Use matching arch/bits options for an x86 target; other architectures require a platform port."
        )
    if env["platform"] == "win_nt4" and not env.get("use_mingw", True):
        fail("win_nt4 requires MinGW GCC. Use use_mingw=yes with a qualified x86_32 MSVCRT/POSIX toolchain.")
    if env.get("use_llvm", False) and not env.get("use_mingw", True):
        fail("LLVM builds require LLVM-MinGW, not clang-cl: use use_mingw=yes.")
    if arch in ("arm32", "arm64") and not env.get("use_llvm", False):
        fail(
            f"{env['platform']} {arch} requires LLVM-MinGW: use use_mingw=yes use_llvm=yes and MINGW_LLVM_{arch.upper()}_PREFIX."
        )
    if env.get("use_llvm", False) and env["platform"] != "win_nt6":
        fail(
            f"{env['platform']} does not yet support LLVM-MinGW. Use use_llvm=no with a qualified MSVCRT/POSIX GCC toolchain, or platform=windows for LLVM builds."
        )


def get_flags():
    return [
        ("modules_enabled_by_default", False),
        ("module_bcdec_enabled", True),
        ("module_bmp_enabled", True),
        ("module_csg_enabled", True),
        ("module_cvtt_enabled", "${tools}"),
        ("module_dds_enabled", True),
        ("module_enet_enabled", True),
        ("module_etcpak_enabled", True),
        ("module_freetype_enabled", True),
        ("module_gdscript_enabled", True),
        ("module_gltf_enabled", True),
        ("module_gridmap_enabled", True),
        ("module_hdr_enabled", True),
        ("module_jpg_enabled", True),
        ("module_jsonrpc_enabled", True),
        ("module_mbedtls_enabled", True),
        ("module_minimp3_enabled", True),
        ("module_navigation_enabled", True),
        ("module_ogg_enabled", True),
        ("module_opensimplex_enabled", True),
        ("module_squish_enabled", True),
        ("module_stb_vorbis_enabled", True),
        ("module_svg_enabled", True),
        ("module_tga_enabled", True),
        ("module_theora_enabled", True),
        ("module_tinyexr_enabled", True),
        ("module_upnp_enabled", True),
        ("module_vhacd_enabled", True),
        ("module_vorbis_enabled", True),
        ("module_webp_enabled", True),
        ("module_webrtc_enabled", True),
        ("module_websocket_enabled", True),
        ("module_xatlas_unwrap_enabled", True),
    ]


def configure_msvc(env):
    # SCons defaults to the host architecture. Re-run discovery for the template architecture.
    architecture = "x86" if env["bits"] == "32" else "x86_64"
    env["TARGET_ARCH"] = architecture
    env["MSVC_SETUP_RUN"] = False
    env.Tool("msvc")
    if not env.get("MSVC_VERSION") or not env.WhereIs("cl.exe"):
        fail(f"Could not find MSVC tools for {architecture}. Install the C++ build tools or use use_mingw=yes.")
    env.Tool("mslink")
    env.Tool("mslib")
    env.extra_suffix = ".msvc" + env.extra_suffix

    env.Append(
        CPPDEFINES=["TYPED_METHOD_BIND"],
        CCFLAGS=["/MT" if env["use_static_cpp"] else "/MD", "/utf-8", "/bigobj", "/fp:strict"],
        LINKFLAGS=["/SUBSYSTEM:CONSOLE", "/STACK:8388608", "/INCREMENTAL:NO"],
    )
    if env["target"] == "debug":
        env.Append(CCFLAGS=["/Od"])
    else:
        env.Append(CCFLAGS=[{"speed": "/O2", "size": "/O1", "none": "/Od"}[env["optimize"]]])
    if env["target"] == "debug" or env["debug_symbols"]:
        env.Append(CCFLAGS=["/Zi", "/FS"], LINKFLAGS=["/DEBUG"])
    if env["lto"] == "full":
        env.Append(CCFLAGS=["/GL"], ARFLAGS=["/LTCG"], LINKFLAGS=["/LTCG"])


def configure_mingw(env, minimum, windows_9x=False):
    arch = env["arch"]
    if arch is None or arch == "":
        arch = "x86_32" if env["bits"] == "32" else "x86_64"
    configure_mingw_tools(env, arch)
    # SCons only defaults to the Windows program suffix on Windows hosts.
    env["PROGSUFFIX"] = ".exe"

    env.use_windows_spawn_fix()
    env["split_libmodules"] = True
    if env["target"] == "debug":
        env.Append(CCFLAGS=["-g3"])
    else:
        env.Append(CCFLAGS=[{"speed": "-O2", "size": "-Os", "none": "-O0"}[env["optimize"]]])
        if env["debug_symbols"]:
            env.Append(CCFLAGS=["-g2"])
    env.Append(CCFLAGS=["-ffp-contract=off"])
    if env.get("use_llvm", False):
        env["AS"] = env["CC"]
        env.Append(ASFLAGS=["-c"])
    else:
        env.Append(CCFLAGS=["-Wa,-mbig-obj"])
    major = minimum >> 8
    minor = minimum & 0xFF
    if windows_9x:
        # WINVER uses BCD 0x10/0x90 for 98/ME; PE minor versions are decimal.
        minor = (minor >> 4) * 10 + (minor & 0xF)
    # MinGW lacks the GS cookie metadata needed by subsystem versions >= 6.3
    # (mingw-w64 bug 968). Preserve the API/OS baseline, including ARM64 Windows 10.
    subsystem_major, subsystem_minor = min((major, minor), (6, 2))
    env.Append(
        LINKFLAGS=[
            "-Wl,--subsystem,console",
            "-Wl,--stack,8388608",
            f"-Wl,--major-os-version,{major},--minor-os-version,{minor}",
            f"-Wl,--major-subsystem-version,{subsystem_major},--minor-subsystem-version,{subsystem_minor}",
        ]
    )
    if env["use_static_cpp"]:
        env.Append(LINKFLAGS=["-static"])
    if env["lto"] in ("full", "thin"):
        lto_flag = "-flto=thin" if env["lto"] == "thin" else "-flto"
        env.Append(CCFLAGS=[lto_flag], LINKFLAGS=[lto_flag])


def get_opts(llvm_default=False, mingw_default=True):
    from SCons.Variables import BoolVariable

    return [
        BoolVariable("use_llvm", "Use LLVM-MinGW on NT6 or experimental Microsoft-ABI LLVM on NT4/NT5", llvm_default),
        BoolVariable("use_mingw", "Use MinGW GCC (disable for experimental Microsoft-ABI LLVM)", mingw_default),
        ("mingw_prefix", "Optional MinGW-w64 toolchain root (overrides environment discovery)", ""),
        ("mingw_prefix_32", "i686 MinGW compiler prefix", os.getenv("MINGW32_PREFIX", "")),
        ("mingw_prefix_64", "x86_64 MinGW compiler prefix", os.getenv("MINGW64_PREFIX", "")),
        BoolVariable("use_static_cpp", "Link the compiler runtime statically", True),
        BoolVariable("debug_symbols", "Add debugging symbols to release templates", False),
        BoolVariable("separate_debug_symbols", "Create a separate file containing debugging symbols", False),
    ]


def configure_debug_symbols(env, program):
    if not env.msvc and (env["target"] == "debug" or env["debug_symbols"]):
        from drivers.win_legacy.common import platform_builders
        from platform_methods import run_in_subprocess

        # Changing the split option must relink the unstripped program first.
        env.Depends(program, env.Value(bool(env["separate_debug_symbols"])))
        env.AddPostAction(program, run_in_subprocess(platform_builders.make_debug_mingw))
