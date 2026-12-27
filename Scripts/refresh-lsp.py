#!/usr/bin/env python3
"""Rewrites compile_commands.json so clangd (Neovim) understands this project.

Does not build anything. It points clangd at the compiler flags that the last
editor build left in Intermediate/. Run it after moving the project, or after
building with a new .cpp file or module.
"""
import json
import re
from pathlib import Path

PROJECT = Path(__file__).resolve().parent.parent
FLAGS = PROJECT / "Intermediate/Build/Linux/x64/UnrealEditor/Development"


def find_engine():
    """Reads the engine path from the Makefile that Unreal generated."""
    match = re.search(r"^UNREALROOTPATH\s*=\s*(.+)$", (PROJECT / "Makefile").read_text(), re.M)
    if not match:
        raise SystemExit("No UNREALROOTPATH in Makefile. Regenerate the project files.")
    return Path(match.group(1).strip())


def main():
    engine = find_engine()
    sdks = engine / "Engine/Extras/ThirdPartyNotUE/SDKs/HostLinux/Linux_x64"
    compilers = sorted(sdks.glob("*/x86_64-unknown-linux-gnu/bin/clang++"))
    if not compilers:
        raise SystemExit(f"No Unreal clang++ under {sdks}")
    compiler = str(compilers[-1])

    entries, missing = [], []
    for source in sorted((PROJECT / "Source").rglob("*.cpp")):
        module = source.relative_to(PROJECT / "Source").parts[0]
        flags = FLAGS / module / f"{source.name}.o.rsp"
        if not flags.exists():
            missing.append(source)
            continue
        entries.append({
            "file": str(source),
            "arguments": [compiler, f"@{flags}"],
            "directory": str(engine / "Engine/Source"),
        })

    # The tests build without Unreal, so they get the flags from Tests/CMakeLists.txt.
    for source in sorted((PROJECT / "Tests").glob("*.cpp")):
        entries.append({
            "file": str(source),
            "arguments": ["/usr/bin/clang++", "-std=c++20", "-Wall", "-Wextra", "-Wshadow",
                          f"-I{PROJECT / 'Source/DuelSim/Public'}", "-c", str(source)],
            "directory": str(PROJECT),
        })

    (PROJECT / "compile_commands.json").write_text(json.dumps(entries, indent="\t") + "\n")
    print(f"Wrote {len(entries)} files to compile_commands.json")
    for source in missing:
        print(f"Skipped {source}: build the project once, then run this again")


if __name__ == "__main__":
    main()
