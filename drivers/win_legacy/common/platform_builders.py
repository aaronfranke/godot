"""Post-link actions shared by legacy Windows targets."""

import os
import subprocess

from platform_methods import subprocess_main


def make_debug_mingw(target, source, env):
    dst = str(target[0])
    # Match the modern Windows platform's safeguard against oversized images.
    if env["separate_debug_symbols"] or os.stat(dst).st_size >= 2040109465:
        subprocess.run([env["OBJCOPY"], "--only-keep-debug", dst, f"{dst}.debugsymbols"], check=True)
        subprocess.run([env["STRIP"], "--strip-debug", "--strip-unneeded", dst], check=True)
        subprocess.run([env["OBJCOPY"], f"--add-gnu-debuglink={dst}.debugsymbols", dst], check=True)


if __name__ == "__main__":
    subprocess_main(globals())
