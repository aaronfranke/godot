"""clang-cl launcher for deliberately unsafe, non-linkable NT compile checks.

Emit LLVM IR, lower atomic operations to ordinary operations and relax
mandatory tail calls, then run the real target backend. The normal compiler
remains unchanged. Only nt_compile_check=yes enables this launcher.
"""

import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

OBJECT_OUTPUT_FLAG = "/Fo"  # codespell:ignore fo


def split_response(text):
    """Parse clang-cl's Windows-style response quoting on either host OS."""
    result = []
    word = []
    quoted = False
    present = False
    index = 0
    while index < len(text):
        char = text[index]
        if char.isspace() and not quoted:
            if present:
                result.append("".join(word))
                word, present = [], False
            index += 1
            continue
        present = True
        if char == "\\":
            start = index
            while index < len(text) and text[index] == "\\":
                index += 1
            count = index - start
            if index < len(text) and text[index] == '"':
                word.extend("\\" * (count // 2))
                if count % 2:
                    word.append('"')
                else:
                    quoted = not quoted
                index += 1
            else:
                word.extend("\\" * count)
            continue
        if char == '"':
            quoted = not quoted
        else:
            word.append(char)
        index += 1
    if present:
        result.append("".join(word))
    return result


def expand_responses(arguments, depth=0):
    if depth > 8:
        raise ValueError("Nested compiler response files exceed eight levels")
    result = []
    for arg in arguments:
        if arg.startswith("@"):
            data = Path(arg[1:]).read_bytes()
            text = data.decode("utf-16" if data.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig")
            result.extend(expand_responses(split_response(text), depth + 1))
        else:
            result.append(arg)
    return result


def run_compiler(compiler, arguments, response):
    response.write_text(subprocess.list2cmdline(arguments), encoding="utf-8")
    return subprocess.run([compiler, "@" + str(response)]).returncode


def main():
    compiler = sys.argv[1]
    arguments = expand_responses(sys.argv[2:])
    if "/c" not in arguments and "-c" not in arguments:
        queries = {
            "--version",
            "/?",
            "/help",
            "--help",
            "/E",
            "/EP",
            "/P",
            "/clang:-print-target-triple",
            "/clang:-print-targets",
        }
        if any(arg in queries for arg in arguments):
            return subprocess.run([compiler, *arguments]).returncode
        raise ValueError("The compile-check compiler cannot link; supply /c and an object output")
    if OBJECT_OUTPUT_FLAG in arguments:
        index = arguments.index(OBJECT_OUTPUT_FLAG)
        if index + 1 == len(arguments):
            raise ValueError("Missing object output path")
        arguments[index : index + 2] = [OBJECT_OUTPUT_FLAG + arguments[index + 1]]
    sources = [
        i
        for i, arg in enumerate(arguments)
        if Path(arg).suffix.lower() in (".c", ".cc", ".cpp", ".cxx") and not arg.startswith(("/D", "/FI"))
    ]
    outputs = [i for i, arg in enumerate(arguments) if arg.startswith(OBJECT_OUTPUT_FLAG)]
    if len(sources) != 1 or len(outputs) != 1:
        raise ValueError(f"Compile checks require one C/C++ input and one {OBJECT_OUTPUT_FLAG} object output")
    output_index = outputs[0]
    destination = Path(arguments[output_index][len(OBJECT_OUTPUT_FLAG) :])
    destination.unlink(missing_ok=True)
    destination.with_suffix(destination.suffix + ".failed.ll").unlink(missing_ok=True)
    destination.with_suffix(destination.suffix + ".failed.rsp").unlink(missing_ok=True)
    with tempfile.TemporaryDirectory(prefix="godot-nt-compile-check-") as temporary:
        directory = Path(temporary)
        original = directory / "original.bc"
        lowered = directory / "lowered.ll"
        frontend = list(arguments)
        frontend[output_index] = OBJECT_OUTPUT_FLAG + str(original)
        frontend += ["/clang:-emit-llvm", "-Wno-unused-command-line-argument"]
        result = run_compiler(compiler, frontend, directory / "frontend.rsp")
        if result:
            return result
        optimizer = Path(compiler).with_name("opt.exe" if os.name == "nt" else "opt")
        passes = "lower-atomic"
        if any(arg.startswith("--target=alpha-") for arg in arguments):
            # SROA can form a <3 x i8> load/store even with vectorizers off.
            # Alpha's vector legalizer crashes on it; scalarization preserves
            # the operation while avoiding that unfinished backend path.
            passes += ",scalarizer<load-store>"
        result = subprocess.run(
            [
                str(optimizer),
                "-S",
                "-passes=" + passes,
                str(original),
                "-o",
                str(lowered),
            ]
        ).returncode
        if result:
            return result
        # Microsoft virtual-member-pointer thunks use musttail, which several
        # experimental backends cannot implement. Relaxing it is ABI-unsafe;
        # these objects cannot be linked or used to test runtime behavior.
        lines = lowered.read_text().splitlines(keepends=True)
        for index, line in enumerate(lines):
            if "musttail call " in line:
                line = line.replace("musttail call ", "call ")
                # Varargs thunks forward their caller's unknown arguments with
                # a trailing ellipsis, which is legal only on a musttail call.
                if ", ...)" in line:
                    before, after = line.rsplit(", ...)", 1)
                    line = before + ")" + after
                lines[index] = line
        if "/clang:-femulated-tls" in arguments:
            # LLVM renames emulated TLS storage to __emutls_v.<name>, but
            # leaves the COFF initializer entry associated with the removed
            # original symbol. Group the entry with its initialization function,
            # which survives lowering and has the same deduplication scope.
            definitions = set()
            for index, line in enumerate(lines):
                if 'section ".CRT$XDU"' not in line:
                    continue
                match = re.search(r'comdat\((\$(?:"(?:[^"\\]|\\.)*"|[-a-zA-Z$._0-9]+))\)', line)
                if match:
                    function = re.search(r'constant ptr @("(?:[^"\\]|\\.)*"|[-a-zA-Z$._0-9]+),', line)
                    if not function:
                        raise ValueError("Unrecognized emulated TLS initializer")
                    key = "$" + function[1]
                    lines[index] = line[: match.start(1)] + key + line[match.end(1) :]
                    definitions.add(key + " = comdat any\n")
            text = "".join(lines)
            lines.extend("\n" + definition for definition in sorted(definitions) if definition not in text)
        lowered.write_text("".join(lines))
        backend = list(arguments)
        backend[sources[0]] = str(lowered)
        backend = [arg for arg in backend if arg not in ("/TP", "/TC")]
        backend.append("-Wno-unused-command-line-argument")
        result = run_compiler(compiler, backend, directory / "backend.rsp")
        if result:
            destination.unlink(missing_ok=True)
            # Preserve the lowered IR so backend crashes can be reproduced
            # independently of Godot and the transient frontend response file.
            failed_ir = destination.with_suffix(destination.suffix + ".failed.ll")
            failed_ir.write_bytes(lowered.read_bytes())
            reproducer = [str(failed_ir.resolve()) if arg == str(lowered) else arg for arg in backend]
            destination.with_suffix(destination.suffix + ".failed.rsp").write_text(subprocess.list2cmdline(reproducer))
        return result


if __name__ == "__main__":
    sys.exit(main())
