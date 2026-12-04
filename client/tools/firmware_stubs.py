"""Generate link-only ARM ELF stubs from R800x dynamic exports."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

LIBRARIES = ("stagefright", "utils", "media", "binder", "surfaceflinger_client",
             "android_runtime", "log")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("firmware", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--nm", default="llvm-nm")
    parser.add_argument("--lld", required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as directory:
        source = Path(directory) / "exports.s"
        for library in LIBRARIES:
            soname = f"lib{library}.so"
            table = subprocess.check_output([args.nm, "-D", "--defined-only",
                                             args.firmware / soname], text=True)
            assembly = [".syntax unified"]
            for line in table.splitlines():
                match = re.fullmatch(r"[0-9a-f]+ ([TtWwBDRV]) ([A-Za-z_.$][\w.$]*)", line.strip())
                if match:
                    kind, name = match.groups()
                    function = kind in "TtWw"
                    assembly += [".text" if function else ".data", ".p2align 2",
                                 f".global {name}", f".type {name},%{'function' if function else 'object'}",
                                 f"{name}:", "bx lr" if function else ".word 0"]
            source.write_text("\n".join(assembly) + "\n")
            subprocess.run(["clang", "--target=armv7a-linux-androideabi10", "-nostdlib",
                            "-shared", "-fuse-ld=" + args.lld, "-Wl,-soname," + soname,
                            "-o", str(args.output / soname), str(source)], check=True)


if __name__ == "__main__":
    main()
