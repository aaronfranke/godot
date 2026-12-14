from drivers.win_legacy.nt import build_helpers as nt_build


def is_active():
    return True


def get_name():
    return "Windows NT 4"


def get_supported_arches():
    return ["x86_32", "ppc32", "mips", "alpha"]


def can_build():
    return nt_build.can_build(get_supported_arches())


def get_opts():
    from SCons.Variables import BoolVariable

    return (
        nt_build.get_opts(
            llvm_default='${arch in ("ppc32", "mips", "alpha")}',
            mingw_default='${not (arch in ("ppc32", "mips", "alpha"))}',
        )
        + [
            ("target_win_version", "Minimum Windows NT version (auto = 0x0400 aka Windows NT 4)", "auto"),
            BoolVariable(
                "d3d3_software", "Build Fixed Function D3D3 Software (x86_32 only)", '${arch in ("", "x86_32")}'
            ),
            BoolVariable("d3d7", "Build Fixed Function D3D7 (x86_32 only)", False),
            BoolVariable("d3d9", "Build Fixed Function D3D9", False),
            BoolVariable("opengl1", "Build Fixed Function OpenGL1", True),
            BoolVariable("opengl3", "Build the existing GLES2/GLES3 renderers", False),
        ]
        + nt_build.get_msvc_llvm_opts()
    )


def get_flags():
    return [("bits", "32")] + nt_build.get_flags()


def configure(env):
    nt_build.resolve_arch_bits(env)
    if env["bits"] == "default":
        env["bits"] = "32"
    if env["bits"] != "32" or env["d3d7"] or env["d3d9"] or env["opengl3"]:
        nt_build.fail("win_nt4 requires bits=32 and supports D3D3 Software, OpenGL1 or Dummy.")
    floor = 0x0400
    minimum = floor
    try:
        minimum = floor if env["target_win_version"] == "auto" else int(env["target_win_version"], 0)
    except ValueError:
        nt_build.fail("target_win_version must be 'auto' or a numeric Windows version.")
    if minimum < floor or minimum >= 0x0500:
        nt_build.fail(f"Invalid target_win_version for win_nt4: {minimum:#06x}.")
    if env["target_win_version"] == "auto":
        env["target_win_version"] = f"0x{minimum:04x}"
    nt_build.configure(env, minimum)
