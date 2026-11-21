import os
import sys


def _fail(message):
    print("ERROR: " + message, file=sys.stderr)
    sys.exit(255)


def is_active():
    return True


def get_name():
    return "Windows NT 6"


def can_build():
    return False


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
            "Use MinGW GCC instead of MSVC. Strongly recommended for compatibility with old Windows.",
            True,
        ),
        ("mingw_prefix", "Path to the MinGW-w64 MSVCRT toolchain root", os.getenv("MINGW_PREFIX", "")),
        BoolVariable("use_static_cpp", "Link the compiler runtime statically", True),
    ]


def get_flags():
    return [("bits", "64")]


def configure(env):
    if env["bits"] == "default":
        env["bits"] = "64"
    if env["bits"] not in ["32", "64"]:
        _fail("win_nt6 supports only bits=32 or bits=64.")
    # 0x0601 = Windows 7, 0x0602 = Windows 8, 0x0603 = Windows 8.1.
    # 0x0A00 = Both Windows 10 and Windows 11 (Microsoft failed at counting).
    minimum_int = {"arm32": 0x0602, "arm64": 0x0A00}.get(env["arch"], 0x0601)
    target_win_version_int = minimum_int
    if env["target_win_version"] == "auto":
        env["target_win_version"] = f"0x{minimum_int:04x}"
        target_win_version_int = minimum_int
    else:
        try:
            target_win_version_int = int(env["target_win_version"], 0)
        except ValueError:
            _fail("target_win_version must be 'auto' or a numeric Windows NT version such as 0x0601.")
        if target_win_version_int < minimum_int:
            _fail(f"Target Windows NT version too low for `win_nt6` {env['arch']}; minimum is {minimum_int:#06x}.")
        elif target_win_version_int > 0x0A00:
            print(
                "WARNING: "
                "Target Windows NT version is higher than expected. Consider using the modern `platform=windows` instead."
            )
    env["target_win_version_int"] = target_win_version_int
