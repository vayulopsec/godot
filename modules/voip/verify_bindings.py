#!/usr/bin/env python3
"""Run VoIP language examples and exchange Opus packets between them."""

import argparse
import os
import subprocess
from pathlib import Path


def run(arguments, directory, environment, expected=None):
    result = subprocess.run(
        [str(argument) for argument in arguments],
        cwd=directory,
        env=environment,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=120,
    )
    output = result.stdout + result.stderr
    if result.returncode != 0 or "ERROR:" in output or (expected and expected not in output):
        raise RuntimeError(f"Command failed: {subprocess.list2cmdline([str(arg) for arg in arguments])}\n{output}")
    print(expected or "Project import passed.", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--godot", type=Path, required=True, help="Custom .NET editor with completed bindings")
    parser.add_argument("--dotnet", type=Path, help="Optional SDK executable used by the .NET editor")
    args = parser.parse_args()

    module = Path(__file__).resolve().parent
    godot = args.godot.resolve(strict=True)
    environment = os.environ.copy()
    if args.dotnet:
        dotnet = args.dotnet.resolve(strict=True)
        environment["DOTNET_ROOT"] = str(dotnet.parent)
        environment["PATH"] = str(dotnet.parent) + os.pathsep + environment["PATH"]
    projects = [
        (module / "examples/gdscript", "VoIP GDScript bindings passed."),
        (module / "examples/csharp", "VoIP C# bindings passed."),
        (module / "examples/cpp/project", "VoIP C++ GDExtension bindings passed."),
    ]
    output = module / ".bindings"
    output.mkdir(exist_ok=True)
    for project, _expected in projects:
        run([godot, "--headless", "--editor", "--path", project, "--import"], module, environment)
    # Every producer writes a packet, then every other language decodes it.
    for index, (project, expected) in enumerate(projects):
        packet = output / f"language_{index}.opus"
        run([godot, "--headless", "--path", project, "--", f"--output={packet}"], module, environment, expected)
        if not packet.is_file() or not 0 < packet.stat().st_size <= 1275:
            raise RuntimeError(f"The example did not write a valid-size packet to {packet}")
        for other_project, other_expected in projects:
            if other_project != project:
                run(
                    [godot, "--headless", "--path", other_project, "--", f"--input={packet}"],
                    module,
                    environment,
                    other_expected,
                )
    print("All three language APIs and all six cross-language packet exchanges passed.")


if __name__ == "__main__":
    main()
