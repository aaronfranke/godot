"""Build helpers shared by Windows targets."""

import os
import subprocess
import sys


def fail(message):
    print(f"ERROR: {message}", file=sys.stderr)
    sys.exit(255)


def resolve_arch_bits(env):
    """Let an explicit architecture override platform bitness defaults."""
    from SCons.Script import ARGUMENTS

    arch = env["arch"]
    bits = {"x86_32": "32", "x86_64": "64", "arm64": "64"}.get(arch)
    if bits:
        if "bits" in ARGUMENTS and env["bits"] not in ("default", bits):
            fail(f"arch={arch} requires bits={bits}, not bits={env['bits']}.")
        env["bits"] = bits


def configure_mingw_tools(env, arch):
    """Select one complete MinGW toolchain before invoking any compiler probes."""
    from SCons.Script import ARGUMENTS

    validate_toolchain(env, arch)
    if env.get("windows_mingw_tools"):
        env.PrependENVPath("PATH", env["windows_mingw_bin"])
        env.Replace(**env["windows_mingw_tools"])
        return
    triple = {
        "x86_32": "i686-w64-mingw32",
        "x86_64": "x86_64-w64-mingw32",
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
    env["windows_mingw_tools"] = tools
    env["windows_mingw_bin"] = directory
    print(f"MinGW {compiler} ({arch}): {directory} (selected by {source})")


def validate_toolchain(env, arch):
    """Reject unsupported compiler and architecture combinations before discovery."""
    if arch not in ("x86_32", "x86_64", "arm64"):
        fail(f"Unsupported MinGW architecture {arch}. Use x86_32, x86_64, or arm64.")
    if env.get("arch") and env["arch"] != arch:
        fail(f"Requested arch={env['arch']} conflicts with the resolved {arch} target. Use matching arch/bits options.")
    if env.get("use_llvm", False) and not env.get("use_mingw", True):
        fail("LLVM builds require LLVM-MinGW, not clang-cl: use use_mingw=yes.")
    if arch == "arm64" and not env.get("use_llvm", False):
        fail(f"MinGW {arch} requires LLVM-MinGW: use use_llvm=yes and MINGW_LLVM_{arch.upper()}_PREFIX.")


def configure_debug_symbols(env, program):
    if not env.msvc and (env["target"] == "debug" or env["debug_symbols"]):
        from drivers.windows import platform_builders
        from platform_methods import run_in_subprocess

        # Changing the split option must relink the unstripped program first.
        env.Depends(program, env.Value(bool(env["separate_debug_symbols"])))
        env.AddPostAction(program, run_in_subprocess(platform_builders.make_debug_mingw))
