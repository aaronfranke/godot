import os
import sys

from drivers.win_legacy.nt import build_helpers as nt_build
from methods import print_error, print_warning
from platform_methods import validate_arch


def _fail(message):
    print_error(message)
    sys.exit(255)


def is_active():
    return True


def get_name():
    return "Windows NT 6"


def can_build():
    return os.name == "nt"


def get_opts():
    from SCons.Variables import BoolVariable

    return [
        (
            "target_win_version",
            "Minimum Windows NT version (auto = Windows 7 on x86, Windows 8 on ARM32, Windows 10 on ARM64)",
            "auto",
        ),
        BoolVariable(
            "use_mingw",
            "Use MinGW instead of MSVC. Strongly recommended for compatibility with old Windows.",
            True,
        ),
        ("mingw_prefix", "MinGW-w64 toolchain root (overrides environment discovery)", ""),
        BoolVariable("use_llvm", "Use LLVM-MinGW (required for ARM)", '${arch in ("arm32", "arm64")}'),
        BoolVariable("use_static_cpp", "Link the compiler runtime statically", True),
        BoolVariable(
            "d3d3_software", "Build the Fixed Function Direct3D 3 software device backend (x86_32 only)", False
        ),
        BoolVariable("d3d7", "Build the Fixed Function Direct3D 7 device backend (x86_32 only)", False),
        BoolVariable("d3d9", "Build the Fixed Function Direct3D 9 device backend", True),
        BoolVariable("opengl1", "Build the Fixed Function OpenGL 1.1 device backend", '${arch != "arm32"}'),
    ]


def get_flags():
    # Windows RT has native D3D9, but no system OpenGL implementation.
    return nt_build.get_flags("x86_64", opengl3='${arch != "arm32"}')


def get_tools(env):
    return nt_build.get_tools(env)


def configure(env):
    arch = env["arch"]
    validate_arch(arch, get_name(), ["x86_32", "x86_64", "arm32", "arm64"])
    if env["rendering_device"]:
        _fail(f"{env['platform']} currently supports Fixed Function, Compatibility, or headless rendering.")
    if env["d3d7"] and arch != "x86_32":
        _fail("Direct3D 7 requires arch=x86_32. Use d3d7=no for other architectures.")
    if env.get("d3d3_software", False) and arch != "x86_32":
        _fail("Direct3D 3 Software requires arch=x86_32. Use d3d3_software=no for other architectures.")

    # 0x0601 = Windows 7, 0x0602 = Windows 8, 0x0603 = Windows 8.1.
    # 0x0A00 = Both Windows 10 and Windows 11 (Microsoft failed at counting).
    minimum_int = {"arm32": 0x0602, "arm64": 0x0A00}.get(arch, 0x0601)
    target_win_version_int = minimum_int
    if env["target_win_version"] == "auto":
        env["target_win_version"] = f"0x{minimum_int:04x}"
    else:
        try:
            target_win_version_int = int(env["target_win_version"], 0)
        except ValueError:
            _fail("target_win_version must be 'auto' or a numeric Windows NT version such as 0x0601.")
        if target_win_version_int < minimum_int:
            too_low_msg = "Target Windows NT version too low for `win_nt6` "
            too_low_msg += f"{env['arch']}; minimum is {hex(minimum_int)}."
            if arch in ("x86_32", "x86_64"):
                too_low_msg += " Consider using `platform=win_nt5` instead."
            _fail(too_low_msg)
        elif target_win_version_int > 0x0A00:
            print_warning(
                "Target Windows NT version is higher than expected. Consider using the modern `platform=windows` instead."
            )

    # Copy the validated target version to the environment, and configure with it.
    env["target_win_version_int"] = target_win_version_int
    if env["target_win_version"] == "auto":
        env["target_win_version"] = f"0x{target_win_version_int:04x}"
    nt_build.configure(env, target_win_version_int)
