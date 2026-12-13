#!/usr/bin/env python3
"""Generate bindings from a custom Godot editor containing the voip module."""

import argparse
import json
import os
import subprocess
import sys
from pathlib import Path
from xml.etree import ElementTree


def run(arguments, directory, environment):
    print("Running:", subprocess.list2cmdline([str(argument) for argument in arguments]), flush=True)
    subprocess.run([str(argument) for argument in arguments], cwd=directory, env=environment, check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--godot", type=Path, required=True, help="Custom editor executable built with voip enabled")
    parser.add_argument(
        "--csharp", action="store_true", help="Generate and build GodotSharp, the .NET SDK, and the C# example"
    )
    parser.add_argument("--dotnet", type=Path, help="Optional path to a .NET SDK executable (10.0 or newer)")
    parser.add_argument("--godot-cpp", type=Path, help="Build the C++ example with this godot-cpp checkout")
    parser.add_argument("--jobs", type=int, default=4, help="Parallel C++ build jobs")
    args = parser.parse_args()

    module = Path(__file__).resolve().parent
    root = module.parent.parent
    godot = args.godot.resolve(strict=True)
    environment = os.environ.copy()
    dotnet = "dotnet"
    if args.dotnet:
        dotnet = args.dotnet.resolve(strict=True)
        environment["DOTNET_ROOT"] = str(dotnet.parent)
        environment["PATH"] = str(dotnet.parent) + os.pathsep + environment["PATH"]

    if args.jobs <= 0:
        parser.error("--jobs must be positive")

    # The standard .NET startup needs GodotSharp, which this command is about
    # to generate. Godot skips .NET startup for the glue generation command.
    if args.csharp:
        version_result = subprocess.run([str(godot), "--version"], capture_output=True, text=True, check=True)
        if ".mono." not in version_result.stdout:
            raise RuntimeError("Build the editor with module_mono_enabled=yes before generating C# bindings.")
        run([godot, "--headless", "--generate-mono-glue", root / "modules/mono/glue"], root, environment)
        generated = root / "modules/mono/glue/GodotSharp/GodotSharp/Generated/GodotObjects"
        for name in ["AudioOpusEncoder", "AudioOpusDecoder", "AudioRNNoise"]:
            if not (generated / f"{name}.cs").is_file():
                raise RuntimeError(f"The editor did not generate the required {name} C# class.")
        run(
            [
                sys.executable,
                root / "modules/mono/build_scripts/build_assemblies.py",
                "--godot-output-dir",
                root / "bin",
            ],
            root,
            environment,
        )
        # Use the package version produced from this checkout, including overridden dev/beta versions.
        versions = ElementTree.parse(root / "modules/mono/SdkPackageVersions.props")
        version = versions.findtext("./PropertyGroup/PackageVersion_Godot_NET_Sdk")
        if not version:
            raise RuntimeError("Could not determine the custom Godot.NET.Sdk package version.")
        project_file = module / "examples/csharp/VoipBindings.csproj"
        project = ElementTree.parse(project_file).getroot()
        sdk = f"Godot.NET.Sdk/{version}"
        if project.get("Sdk") != sdk:
            project.set("Sdk", sdk)
            ElementTree.indent(project, space="  ")
            with project_file.open("w", encoding="utf-8-sig", newline="\r\n") as stream:
                stream.write(ElementTree.tostring(project, encoding="unicode") + "\n")
        run([dotnet, "build", "VoipBindings.csproj"], module / "examples/csharp", environment)

    output = module / ".bindings"
    output.mkdir(exist_ok=True)
    run([godot, "--headless", "--dump-extension-api"], output, environment)
    api_file = output / "extension_api.json"
    with api_file.open(encoding="utf-8") as stream:
        api = json.load(stream)
    classes = {entry["name"] for entry in api["classes"]}
    required = {"AudioOpusEncoder", "AudioOpusDecoder", "AudioRNNoise"}
    if missing := required - classes:
        raise RuntimeError(f"The editor does not expose the required VoIP classes: {sorted(missing)}")

    if args.godot_cpp:
        run(
            [
                sys.executable,
                "-m",
                "SCons",
                f"godot_cpp={args.godot_cpp.resolve(strict=True)}",
                f"custom_api_file={api_file}",
                "target=template_debug",
                f"-j{args.jobs}",
            ],
            module / "examples/cpp",
            environment,
        )

    print(f"VoIP extension API generated at {api_file}")


if __name__ == "__main__":
    main()
