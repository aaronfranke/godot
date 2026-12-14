"""Experimental classic NT targets using the Microsoft ABI, rather than MinGW."""

import os
import shlex
import subprocess
import sys
from pathlib import Path

from drivers.win_legacy.common.build_helpers import fail

# NT's PowerPC and MIPS ports are little-endian. Alpha uses the TASO ABI
# (32-bit pointers), despite having 64-bit registers.
TARGETS = {
    "ppc32": ("powerpcle-pc-windows-msvc12.0", "PPC"),
    "mips": ("mipsel-pc-windows-msvc12.0", "MIPS"),
    "alpha": ("alpha-pc-windows-msvc12.0", "ALPHA"),
    "ia64": ("ia64-pc-windows-msvc", "IA64"),
}


def get_opts():
    from SCons.Variables import BoolVariable

    return [
        ("msvc_llvm_prefix", "Microsoft-ABI LLVM root (overrides MSVC_LLVM_<ARCH>_PREFIX)", ""),
        (
            "nt_sdk_prefix",
            "NT SDK root containing lib/PPC, lib/MIPS, lib/ALPHA or lib/IA64",
            os.getenv("NT_SDK_PREFIX", ""),
        ),
        ("nt_headers", "MinGW-w64 Windows/C headers for experimental NT targets (directory containing winnt.h)", ""),
        ("nt_cpp_headers", "Target C++17 library headers for experimental NT targets", ""),
        BoolVariable(
            "nt_compile_check",
            "Unsafe CPU/ABI compilation experiment: lower atomics and disable linking",
            False,
        ),
    ]


def can_build(arches):
    from SCons.Script import ARGUMENTS

    if os.name not in ("nt", "posix"):
        return False
    return "msvc_llvm_prefix" in ARGUMENTS or any(
        os.getenv(f"MSVC_LLVM_{arch.upper()}_PREFIX") for arch in arches if arch in TARGETS
    )


def _find_headers(env, root):
    if env["nt_headers"]:
        candidates = [Path(env["nt_headers"]).expanduser()]
    else:
        roots = [root]
        for arch in ("X86_32", "X86_64", "ARM32", "ARM64"):
            prefix = os.getenv(f"MINGW_LLVM_{arch}_PREFIX")
            if prefix:
                roots.append(Path(prefix).expanduser())
        candidates = [
            directory / suffix for directory in roots for suffix in ("include", "generic-w64-mingw32/include")
        ]
    for directory in candidates:
        if (directory / "winnt.h").is_file() and (directory / "vadefs.h").is_file():
            return directory.resolve()
    fail("Set nt_headers to MinGW-w64's include directory containing winnt.h and vadefs.h.")


def _write_if_changed(path, text):
    if not path.is_file() or path.read_text() != text:
        path.write_text(text)


def _header_overlay(env, headers):
    """Add the classic NT CPU cases without changing the installed SDK headers.

    These are the same omissions encountered by AAW's classic NT port. Keep
    replacements exact, so a changed SDK fails visibly instead of corrupting it.
    CONTEXT remains opaque: this is sufficient for the APIs used by this port,
    but cannot be used for stack walking or exception-context manipulation.
    """
    directory = Path(env.Dir(f"#bin/nt_headers/{env['arch']}").abspath)
    directory.mkdir(parents=True, exist_ok=True)
    cpus = "defined(_M_PPC) || defined(_M_MRX000) || defined(_M_ALPHA) || defined(_M_IA64)"
    replacements = {
        "winbase.h": [
            (
                "#if !defined (__WIDL__) && defined (__MINGW_INTRIN_INLINE)\n\n/* Clang has support",
                f"#if !defined (__WIDL__) && defined (__MINGW_INTRIN_INLINE) && !({cpus})\n\n/* Clang has support",
            ),
        ],
        "winnt.h": [
            (
                "#elif !defined (RC_INVOKED) && !defined (__WIDL__)\n#error No supported target architecture.",
                f"#elif {cpus}\n#define PROBE_ALIGNMENT(_s) (TYPE_ALIGNMENT (_s) > TYPE_ALIGNMENT (DWORD) ? TYPE_ALIGNMENT (_s) : TYPE_ALIGNMENT (DWORD))\n"
                "#elif !defined (RC_INVOKED) && !defined (__WIDL__)\n#error No supported target architecture.",
            ),
            (
                "#else\n#error Must define a target architecture.\n#endif",
                f"#elif {cpus}\n#define SYSTEM_CACHE_ALIGNMENT_SIZE 128\n#else\n#error Must define a target architecture.\n#endif",
            ),
        ],
        "vadefs.h": [
            (
                "#elif defined(_MSC_VER)\n  typedef char *  va_list;",
                f"#elif defined(_MSC_VER) && ({cpus})\n  typedef __builtin_va_list va_list;\n#elif defined(_MSC_VER)\n  typedef char *  va_list;",
            ),
            (
                "#elif !defined(__WIDL__)\n#error VARARGS not implemented for this compiler",
                "#elif !defined(__WIDL__) && !defined(RC_INVOKED)\n#error VARARGS not implemented for this compiler",
            ),
            (
                "#else\n\n#error VARARGS not implemented for this TARGET",
                f"#elif {cpus}\n#define _crt_va_start(v,l) __builtin_va_start(v,l)\n#define _crt_va_arg(v,l) __builtin_va_arg(v,l)\n"
                "#define _crt_va_end(v) __builtin_va_end(v)\n#define _crt_va_copy(d,s) __builtin_va_copy(d,s)\n"
                "#else\n\n#error VARARGS not implemented for this TARGET",
            ),
        ],
    }
    for name, patches in replacements.items():
        text = (headers / name).read_text()
        for old, new in patches:
            if text.count(old) != 1:
                fail(f"Unrecognized {headers / name}; update the classic NT header overlay.")
            text = text.replace(old, new)
        _write_if_changed(directory / name, text)
    # Clang's inttypes.h rejects the old _MSC_VER selected for NT4 unwind data.
    _write_if_changed(directory / "inttypes.h", f'#include "{headers.as_posix()}/inttypes.h"\n')
    # The Microsoft SDK uses this casing; MinGW installs a lowercase filename.
    _write_if_changed(directory / "BaseTsd.h", f'#include "{headers.as_posix()}/basetsd.h"\n')
    return directory


def generate(env):
    """SCons tool: reuse the MSVC builders, with no Visual Studio discovery."""
    arch = env["arch"]
    variable = f"MSVC_LLVM_{arch.upper()}_PREFIX"
    root = env["msvc_llvm_prefix"] or os.getenv(variable)
    if not root:
        fail(f"Set {variable} or msvc_llvm_prefix to a Microsoft-ABI LLVM root containing bin.")
    root = Path(root).expanduser().resolve()
    directory = root / "bin"
    names = {"CC": "clang-cl", "CXX": "clang-cl", "LINK": "lld-link", "AR": "llvm-lib", "RC": "llvm-rc"}
    tools = {}
    for key, name in names.items():
        tool = env.WhereIs(name, path=str(directory))
        if not tool:
            fail(f"Could not find {name} in {directory}. Correct {variable} or msvc_llvm_prefix.")
        tools[key] = os.path.basename(tool)
    env.PrependENVPath("PATH", str(directory))
    triple, _machine = TARGETS[arch]
    try:
        actual = subprocess.check_output(
            [str(directory / tools["CC"]), f"--target={triple}", "/clang:-print-target-triple"],
            env=env["ENV"],
            text=True,
            stderr=subprocess.STDOUT,
            timeout=15,
        ).strip()
        targets = subprocess.check_output(
            [str(directory / tools["CC"]), "/clang:-print-targets"],
            env=env["ENV"],
            text=True,
            stderr=subprocess.STDOUT,
            timeout=15,
        )
    except (OSError, subprocess.SubprocessError) as error:
        fail(f"Cannot query {directory / tools['CC']}: {error}")
    if actual != triple:
        fail(f"Expected compiler target {triple}, found {actual}.")
    backend = {"ppc32": "ppc32le", "mips": "mipsel", "alpha": "alpha", "ia64": "ia64"}[arch]
    if backend not in {line.split()[0] for line in targets.splitlines() if line.split()}:
        fail(f"{directory / tools['CC']} has no {backend} backend. Select an LLVM build with the classic NT targets.")
    # Load only the command builders. These cross compilers don't use vcvars.bat.
    env["MSVC_SETUP_RUN"] = True
    for tool in ("msvc", "mslink", "mslib"):
        env.Tool(tool)
    env.Replace(**tools)
    env.Replace(PROGSUFFIX=".exe", SHLIBPREFIX="", SHLIBSUFFIX=".dll", RANLIB="", RANLIBCOM="")
    env["win_legacy_msvc_llvm"] = True
    env["win_legacy_msvc_llvm_root"] = str(root)
    print(f"Microsoft-ABI LLVM ({arch}): {directory}")


def configure(env, minimum, system_libs):
    arch = env["arch"]
    root = Path(env["win_legacy_msvc_llvm_root"])
    triple, machine = TARGETS[arch]
    headers = _find_headers(env, root)
    overlay = _header_overlay(env, headers)
    sdk = env["nt_sdk_prefix"]
    if not sdk:
        fail("Set NT_SDK_PREFIX or nt_sdk_prefix to the NT SDK root containing lib/<ARCH> import libraries.")
    sdk_lib = Path(sdk).expanduser().resolve() / "lib" / machine
    # Missing libraries are reported by the linker. In particular, IA64 can be
    # used for compile-only experiments before an IA64 SDK has been installed.
    env.Append(LIBPATH=[str(sdk_lib)], LIBS=system_libs + ["kernel32", "msvcrt"])
    env.Append(
        CCFLAGS=[
            f"--target={triple}",
            "/GS-",
            "/X",
            "/clang:-fgnuc-version=4.2.1",
            "/clang:-fno-ms-compatibility",
            "/utf-8",
            "/clang:-ffp-contract=off",
        ]
    )
    env.Append(CCFLAGS=["/FI" + env.File("#drivers/win_legacy/common/msvc_llvm_prelude.h").abspath])
    cpp_headers = env["nt_cpp_headers"]
    if not cpp_headers:
        cpp_headers = next(
            (str(path) for path in (root / "include/c++/v1", headers / "c++/v1") if (path / "cstddef").is_file()),
            str(root / "include/c++/v1"),
        )
    if not (Path(cpp_headers).expanduser() / "cstddef").is_file():
        fail(
            f"No C++17 library headers in {cpp_headers}. Set nt_cpp_headers to target-compatible C++ headers (directory containing cstddef)."
        )
    # A C++ library must be built for this target ABI; host and MinGW binaries
    # are never suitable. The headers can be supplied for compile-only work.
    # /imsvc is searched after Clang's builtin C headers. libc++'s C wrappers
    # must come first (e.g. its stddef.h before Clang's stddef.h).
    env.Append(CXXFLAGS=["/I" + str(Path(cpp_headers).expanduser().resolve())])
    if (Path(cpp_headers).expanduser() / "__config").is_file():
        env.Append(CPPDEFINES=["_LIBCPP_NO_VCRUNTIME", "_LIBCPP_NO_AUTO_LINK"])
        env.Append(LIBS=["libc++" if env.get("use_static_cpp", True) else "c++"])
    env.Append(CCFLAGS=["/I" + str(overlay), "/imsvc" + str(headers)])
    env.Append(RCFLAGS=["/I" + str(overlay), "/I" + str(headers)])
    # Tell libc++ that its C headers are MinGW-w64's. The target triple still
    # selects the Microsoft C++ ABI; this doesn't turn it into a MinGW target.
    env.Append(
        CPPDEFINES=[
            "TYPED_METHOD_BIND",
            "__MINGW32__",
            "__CRT__NO_INLINE",
            ("_USE_MATH_DEFINES", ""),
            ("__USE_MINGW_ANSI_STDIO", 0),
        ]
    )
    # SLJIT's Windows backend defaults to x86 for unknown CPUs. Its classic
    # NT calling conventions and executable-memory support need porting first.
    env["builtin_pcre2_with_jit"] = False
    if arch != "ia64":
        env.Append(CCFLAGS=["-mllvm", "-enable-shrink-wrap=false"])
    if arch == "ppc32":
        # SLP scheduling asserts in Bullet btHingeConstraint on this LLVM fork.
        env.Append(CCFLAGS=["/clang:-fno-slp-vectorize"])
        # NT's Microsoft ABI uses double precision for long double, rather
        # than PowerPC's default IBM double-double type (which the Microsoft
        # C++ mangler cannot represent).
        env.Append(CCFLAGS=["/clang:-mlong-double-64"])
        # A TLS offset relocation is incorrectly folded into an indexed
        # preincrement store, which the COFF instruction encoder cannot emit.
        env.Append(CCFLAGS=["-mllvm", "-ppc-preinc=false"])
        # The MI peephole also treats COFF relocation operands as immediates.
        env.Append(CCFLAGS=["-mllvm", "-ppc-peephole=false", "-mllvm", "-ppc-late-peephole=false"])
    if arch == "ia64":
        # Greedy allocation asserts in PCRE2 parse_regex; basic allocation
        # compiles the reproducer with the machine verifier enabled.
        env.Append(CCFLAGS=["-mllvm", "-regalloc=basic"])
    if arch == "alpha":
        # The fork advertises __BITINT_MAXWIDTH__ although Alpha rejects even
        # dependent _BitInt types. libc++ otherwise fails before code generation.
        env.Append(CCFLAGS=["/U__BITINT_MAXWIDTH__"])
        # libc++ uses __alpha as a random-distribution parameter. Keep the
        # unambiguous __alpha__ and _M_ALPHA architecture macros available.
        env.Append(CXXFLAGS=["/U__alpha"])
        env.Append(CCFLAGS=["-Xclang", "-target-abi", "-Xclang", "taso"])
        # Work around the fork's EV4 unaligned-store scheduling bug (also seen
        # in AAW). Remove once the backend fix has been validated on NT Alpha.
        env.Append(
            CCFLAGS=[
                "/clang:-fno-builtin",
                "-mllvm",
                "-max-store-memcpy=1",
                "-mllvm",
                "-max-store-memset=1",
                "-mllvm",
                "-combiner-store-merging=false",
            ]
        )
    subsystem = "WINDOWS" if env["win_legacy_windowed"] else "CONSOLE"
    env["win_legacy_subsystem_suffix"] = f",{minimum >> 8}.{minimum & 0xFF}"
    env.Append(
        LINKFLAGS=[
            f"/MACHINE:{machine}",
            f"/SUBSYSTEM:{subsystem}" + env["win_legacy_subsystem_suffix"],
            f"/OSVERSION:{minimum >> 8}.{minimum & 0xFF}",
            "/STACK:8388608",
            "/INCREMENTAL:NO",
            "/MANIFEST:NO",
        ]
    )
    env.Append(LIBPATH=[str(root / "lib" / machine)])
    env.extra_suffix = ".llvm" + env.extra_suffix
    if env["lto"] not in ("auto", "none"):
        fail("Experimental Microsoft-ABI LLVM targets currently require lto=none.")
    if env.get("win_legacy_record_objects", False):
        configure_object_check(env)
    if env.get("nt_compile_check", False):
        _compile_check_headers(env, Path(cpp_headers).expanduser().resolve())
        configure_compile_check(env)


def _compile_check_headers(env, headers):
    """Generate unverified libc++/CRT overlays for non-linkable compile checks."""
    source = headers / "string"
    if not (headers / "__config").is_file() or not source.is_file():
        return
    original = "_LIBCPP_NO_UNIQUE_ADDRESS __padding<sizeof(value_type) - 1> __padding_;"
    text = source.read_text()
    if text.count(original) != 2:
        fail(f"Unrecognized {source}; update the compile-check libc++ overlay.")
    # clang-cl ignores both no_unique_address spellings on these targets.
    # A zero-length array avoids the extra byte for char. This is deliberately
    # restricted to non-linkable compile checks, not a supported libc++ ABI.
    text = text.replace(original, "unsigned char __padding_[sizeof(value_type) - 1];")
    directory = Path(env.Dir(f"#bin/nt_headers/{env['arch']}/compile_check").abspath)
    directory.mkdir(parents=True, exist_ok=True)
    _write_if_changed(directory / "string", text)
    source = headers / "__type_traits/make_transparent.h"
    text = source.read_text()
    original = "static_assert(is_empty<_Comparator>::value);"
    if text.count(original) != 1:
        fail(f"Unrecognized {source}; update the compile-check libc++ overlay.")
    # A wrapper containing an empty comparator is not itself empty when the
    # compiler ignores no_unique_address. Keep this ABI exception local.
    text = text.replace(original, "// Empty-member layout is unsupported in this compile-only ABI.")
    (directory / "__type_traits").mkdir(exist_ok=True)
    _write_if_changed(directory / "__type_traits/make_transparent.h", text)
    if env["arch"] == "alpha":
        source = headers / "bitset"
        text = source.read_text()
        original = "#  if defined(_LIBCPP_COMPILER_CLANG_BASED) && !defined(_LIBCPP_CXX03_LANG)"
        if text.count(original) != 1:
            fail(f"Unrecognized {source}; update the compile-check libc++ overlay.")
        text = text.replace(original, original + " && defined(__BITINT_MAXWIDTH__)")
        _write_if_changed(directory / "bitset", text)
    # MinGW's setjmp header has no definitions for these NT ABIs. These
    # deliberately distinct function names and opaque storage only allow
    # compilation; neither the buffer layout nor calling convention is usable.
    _write_if_changed(
        directory / "setjmp.h",
        "#pragma once\n"
        "#ifndef WIN_LEGACY_COMPILE_CHECK\n#error Compile-check header used outside compile-check mode\n#endif\n"
        '#ifdef __cplusplus\nextern "C" {\n#endif\n'
        "typedef __declspec(align(16)) unsigned char jmp_buf[1024];\n"
        "int godot_nt_compile_check_setjmp(jmp_buf);\n"
        "__declspec(noreturn) void godot_nt_compile_check_longjmp(jmp_buf, int);\n"
        "#define setjmp godot_nt_compile_check_setjmp\n"
        "#define longjmp godot_nt_compile_check_longjmp\n"
        "#ifdef __cplusplus\n}\n#endif\n",
    )
    env.Prepend(CXXFLAGS=["/I" + str(directory)])
    env.Prepend(CFLAGS=["/I" + str(directory)])


def configure_compile_check(env):
    """Collect every object, with explicitly unsafe atomic lowering and no links."""
    from SCons.Builder import ListEmitter

    directory = Path(env["win_legacy_msvc_llvm_root"]) / "bin"
    if not env.WhereIs("opt", path=str(directory)):
        fail("nt_compile_check requires opt from the selected LLVM installation.")
    if env["arch"] in ("mips", "ia64"):
        # These COFF backends cannot emit all native TLS relocations. A real
        # build will need an NT-compatible emutls runtime.
        env.Append(CCFLAGS=["/clang:-femulated-tls"])
    if env["arch"] == "ia64":
        env.Append(CCFLAGS=["/clang:-fno-jump-tables", "/clang:-fno-builtin", "-mllvm", "-ia64-enable-ifcvt=false"])
    if env["arch"] == "alpha":
        env.Append(CCFLAGS=["/clang:-fno-vectorize", "/clang:-fno-slp-vectorize"])
    launcher = env.File("#drivers/win_legacy/common/compile_check_clang.py").abspath
    for name in ("CC", "CXX"):
        command = [sys.executable, launcher, str(directory / env[name])]
        env[name] = subprocess.list2cmdline(command) if os.name == "nt" else shlex.join(command)
    env.Append(CPPDEFINES=["WIN_LEGACY_COMPILE_CHECK"])
    env.extra_suffix += ".compile_check"
    alias = env.Alias("nt_compile_check")

    def collect_objects(target, source, env):
        env.Depends(alias, target)
        env.Depends(target, launcher)
        return target, source

    for builder in (env.StaticObject.builder, env.SharedObject.builder):
        for suffix, emitter in builder.emitter.items():
            builder.emitter[suffix] = ListEmitter([emitter, collect_objects])

    def refuse_link(target, source, env):
        print(
            "nt_compile_check produces unsafe objects and cannot link programs or shared libraries. Build the nt_compile_check alias."
        )
        return 1

    env.Replace(LINKCOM=refuse_link, SHLINKCOM=refuse_link, LDMODULECOM=refuse_link)
    print("COMPILE CHECK ONLY: atomics and ABI workarounds are unsafe. Objects are isolated; linking is disabled.")


def configure_object_check(env):
    """Build all configured C/C++ objects without requiring a target runtime/link."""
    import atexit
    import json
    from SCons.Builder import ListEmitter

    alias = env.Alias("nt_objects")
    objects = set()
    mode = "compile_check" if env.get("nt_compile_check", False) else "ordinary"
    directory = Path(env.Dir(f"#bin/nt_build_checks/{env['arch']}").abspath)
    directory.mkdir(parents=True, exist_ok=True)

    def save_manifest():
        (directory / f"{mode}-objects.json").write_text(json.dumps(sorted(objects), indent=2) + "\n")

    atexit.register(save_manifest)

    def collect(target, source, env):
        if any(".sconf_temp" in Path(node.get_abspath()).parts for node in target):
            return target, source
        env.Depends(alias, target)
        objects.update(node.get_abspath() for node in target)
        return target, source

    for builder in (env.StaticObject.builder, env.SharedObject.builder):
        for suffix, emitter in builder.emitter.items():
            builder.emitter[suffix] = ListEmitter([emitter, collect])
