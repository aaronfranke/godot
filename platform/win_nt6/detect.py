from drivers.win_legacy.nt import build_helpers as nt_build


def is_active():
    return True


def get_name():
    return "Windows NT 6"


def get_supported_arches():
    return ["x86_32", "x86_64", "arm32", "arm64"]


def can_build():
    return nt_build.can_build(get_supported_arches())


def get_opts():
    from SCons.Variables import BoolVariable

    return nt_build.get_opts(llvm_default='${arch in ("arm32", "arm64")}') + [
        (
            "target_win_version",
            "Minimum Windows NT version (auto = Windows 7 on x86, Windows 8 on ARM32, Windows 10 on ARM64)",
            "auto",
        ),
        BoolVariable("opengl3", "Build the existing GLES2/GLES3 renderers", '${arch != "arm32"}'),
        BoolVariable(
            "d3d3_software", "Build the Fixed Function Direct3D 3 software device backend (x86_32 only)", False
        ),
        BoolVariable("d3d7", "Build the Fixed Function Direct3D 7 device backend (x86_32 only)", False),
        BoolVariable("d3d9", "Build the Fixed Function Direct3D 9 device backend", True),
        BoolVariable("opengl1", "Build the Fixed Function OpenGL 1.1 device backend", '${arch != "arm32"}'),
    ]


def get_flags():
    return [("bits", "64"), ("module_bullet_enabled", True)] + nt_build.get_flags()


def configure(env):
    nt_build.resolve_arch_bits(env)
    arch = env["arch"]
    if env["bits"] == "default":
        env["bits"] = "64"

    # 0x0601 = Windows 7, 0x0602 = Windows 8, 0x0603 = Windows 8.1.
    # 0x0A00 = Both Windows 10 and Windows 11 (Microsoft failed at counting).
    minimum_int = {"arm32": 0x0602, "arm64": 0x0A00}.get(arch, 0x0601)
    target_win_version_int = minimum_int
    try:
        if env["target_win_version"] == "auto":
            target_win_version_int = minimum_int
        else:
            target_win_version_int = int(env["target_win_version"], 0)
    except ValueError:
        nt_build.fail("target_win_version must be 'auto' or a numeric Windows version.")
    if target_win_version_int < minimum_int:
        too_low_msg = "Target Windows NT version too low for `win_nt6` "
        too_low_msg += f"{env['arch']}; minimum is {hex(minimum_int)}."
        if arch in ("x86_32", "x86_64"):
            too_low_msg += " Consider using `platform=win_nt5` instead."
        nt_build.fail(too_low_msg)
    if target_win_version_int > 0x0A00:
        print("WARNING: Target Windows NT version is higher than expected. Consider using platform=windows instead.")

    # Copy the validated target version to the environment, and configure with it.
    env["target_win_version_int"] = target_win_version_int
    if env["target_win_version"] == "auto":
        env["target_win_version"] = f"0x{target_win_version_int:04x}"
    nt_build.configure(env, target_win_version_int)
