from drivers.win_legacy.common import build_helpers as legacy_build

fail = legacy_build.fail
resolve_arch_bits = legacy_build.resolve_arch_bits


def can_build(arches):
    from drivers.win_legacy.common import msvc_llvm

    return legacy_build.can_build_mingw([a for a in arches if a not in msvc_llvm.TARGETS]) or msvc_llvm.can_build(
        arches
    )


def get_opts(llvm_default=False, mingw_default=True):
    return legacy_build.get_opts(llvm_default, mingw_default)


def get_msvc_llvm_opts():
    from drivers.win_legacy.common import msvc_llvm

    return msvc_llvm.get_opts()


def get_flags():
    return legacy_build.get_flags()


def configure(env, minimum):
    resolve_arch_bits(env)
    if env["bits"] == "default":
        env["bits"] = "64" if env["platform"] == "win_nt6" else "32"
    if env["bits"] not in ("32", "64"):
        fail("Legacy Windows supports bits=32 or bits=64.")
    arch = env["arch"] or ("x86_32" if env["bits"] == "32" else "x86_64")
    if arch != "x86_32" and (env["d3d7"] or env["d3d3_software"]):
        fail("D3D7 and D3D3 Software require arch=x86_32 bits=32; disable both for other architectures.")
    if env["lto"] == "auto":
        env["lto"] = "none"
    if env["lto"] == "thin" and not env.get("use_llvm", False):
        fail("ThinLTO requires LLVM-MinGW: use use_llvm=yes on win_nt6, or lto=none/full.")
    env["target_win_version_int"] = minimum
    legacy_build.validate_toolchain(env, arch)
    expected_bits = "64" if arch in ("x86_64", "arm64", "ia64") else "32"
    if env["bits"] != expected_bits:
        fail(f"arch={arch} requires bits={expected_bits}, not bits={env['bits']}.")
    env.msvc = not env["use_mingw"]
    env.Prepend(CPPPATH=["#platform/" + env["platform"]])
    env.Append(
        CPPDEFINES=[
            "WINDOWS_ENABLED",
            "WIN_LEGACY_NT_ENABLED",
            env["platform"].upper() + "_ENABLED",
            ("WINVER", hex(minimum)),
            ("_WIN32_WINNT", hex(minimum)),
        ]
    )
    fixed_function = any(env.get(option, False) for option in ("d3d3_software", "d3d7", "d3d9", "opengl1"))
    env["fixed_function"] = fixed_function
    env["win_legacy_windowed"] = fixed_function or env.get("opengl3", False)
    if not env["win_legacy_windowed"]:
        env.Append(CPPDEFINES=["WINDOWS_SUBSYSTEM_CONSOLE"])
    system_libs = ["advapi32", "iphlpapi", "ole32", "oleaut32", "shell32", "wbemuuid", "ws2_32"]
    if env["win_legacy_windowed"]:
        env.Append(CPPDEFINES=["WIN_LEGACY_WINDOWED_ENABLED", "WINMIDI_ENABLED"])
        system_libs += ["user32", "gdi32", "imm32", "winmm", "comdlg32"]
    else:
        env.Append(CPPDEFINES=["SERVER_ENABLED"])
    if env.get("opengl3", False):
        # Set desktop GL headers before SCons creates the GLES source objects.
        env.Append(CPPDEFINES=["GLES_ENABLED", "OPENGL_ENABLED", "GLES_OVER_GL", "GLAD_ENABLED"])
        env.Prepend(CPPPATH=["#thirdparty/glad"])
    if env.get("opengl1", False) or env.get("opengl3", False):
        system_libs.append("opengl32")
    if env["d3d7"] or env["d3d3_software"]:
        system_libs.append("dxguid")
    from drivers.win_legacy.common import msvc_llvm

    if arch in msvc_llvm.TARGETS:
        env["win_legacy_record_objects"] = True
        msvc_llvm.generate(env)
        msvc_llvm.configure(env, minimum, system_libs)
        optimization = (
            "/Od" if env["target"] == "debug" else {"speed": "/O2", "size": "/O1", "none": "/Od"}[env["optimize"]]
        )
        env.Append(CCFLAGS=[optimization])
        if env["target"] == "debug" or env["debug_symbols"]:
            env.Append(CCFLAGS=["/Zi"], LINKFLAGS=["/DEBUG"])
        if minimum < 0x0600:
            env.Append(CPPDEFINES=["MBEDTLS_TEST_SW_INET_PTON"])
    else:
        if env.msvc:
            if minimum < 0x0500:
                fail("NT4 requires an x86_32 MSVCRT/POSIX MinGW toolchain.")
            legacy_build.configure_msvc(env)
            if minimum < 0x0600:
                env.Append(CPPDEFINES=["MBEDTLS_TEST_SW_INET_PTON"])
        else:
            legacy_build.configure_mingw(env, minimum)
            if minimum < 0x0500:
                # NT4 cannot preserve XMM state without a nonstandard SSE driver.
                env.Append(CCFLAGS=["-march=i686", "-mno-sse", "-mno-sse2", "-mfpmath=387"])
    if env.get("win_legacy_msvc_llvm"):
        return  # The experimental tool sets the subsystem and system libraries.
    if env.msvc:
        env["LINKFLAGS"].remove("/SUBSYSTEM:CONSOLE")
        env.Append(LINKFLAGS=["/SUBSYSTEM:WINDOWS" if env["win_legacy_windowed"] else "/SUBSYSTEM:CONSOLE"])
    else:
        env["LINKFLAGS"].remove("-Wl,--subsystem,console")
        env.Append(LINKFLAGS=["-mwindows" if env["win_legacy_windowed"] else "-mconsole"])
    if env.msvc:
        env.Append(LINKFLAGS=[lib + env["LIBSUFFIX"] for lib in system_libs])
    else:
        env.Append(LIBS=system_libs)
        legacy_build.link_crt_thread_atexit(env)
