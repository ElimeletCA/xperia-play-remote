"""Build a diagnostic Moonlight ARMv7 library with upstream Mbed TLS and compiler-rt."""
import argparse
import re
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess as sp

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("core", "mbedtls", "runtime", "sysroot", "lld", "opus"):
        parser.add_argument("--" + key, type=Path, required=True)
    a = parser.parse_args()
    native = Path(__file__).resolve().parents[1] / "native"
    build = native.parent / "build" / "moonlight"
    build.mkdir(parents=True, exist_ok=True)
    apk_libs = native.parent / "build/dex/lib/armeabi-v7a"
    apk_libs.mkdir(parents=True, exist_ok=True)
    args = ["clang", "--target=armv7a-linux-androideabi10", "--sysroot=" + str(a.sysroot),
            "-marm", "-fPIC", "-Os", "-ffunction-sections", "-fdata-sections",
            "-std=gnu11", "-DNDEBUG", "-DHAS_SOCKLEN_T", "-DUSE_MBEDTLS", "-DHAS_FCNTL",
            "-DHAS_POLL", "-DHAS_GETADDRINFO", "-DHAS_GETNAMEINFO", "-DHAS_INET_PTON",
            "-DHAS_INET_NTOP", "-DHAS_MSGHDR_FLAGS", "-Wno-compound-token-split-by-macro"]
    for directory in (a.core/"src", a.core/"enet/include", a.core/"nanors",
                      a.core/"nanors/deps/obl", a.mbedtls/"include", a.opus/"include"):
        args += ["-I", str(directory)]
    files = ([native/"moonlight_probe.c", native/"sunshine_session.c", native/"sunshine_tls.c"] + sorted((a.core/"src").glob("*.c"))
             + sorted(x for x in (a.core/"enet").glob("*.c") if x.name != "win32.c")
             + [a.core/"nanors"/name for name in ("rs.c", "deps/obl/oblas_common.c", "deps/obl/oblas_lite.c")])
    crypto = sorted((a.mbedtls/"library").glob("*.c"))
    opus = []
    for filename, groups in (("opus", ("OPUS_SOURCES",)), ("celt", ("CELT_SOURCES",)),
                              ("silk", ("SILK_SOURCES", "SILK_SOURCES_FIXED"))):
        manifest = (a.opus / (filename + "_sources.mk")).read_text().replace("\\\n", " ")
        for group in groups:
            sources = re.search(r"^" + group + r"\s*=([^\n]+)", manifest, re.M).group(1)
            opus.extend(a.opus / source for source in sources.split())
    runtime = [a.runtime / name for name in ("divsi3.c", "divmodsi4.c", "udivsi3.c", "udivmoddi4.c", "udivmodsi4.c",
                                             "arm/aeabi_uldivmod.S", "arm/aeabi_uidivmod.S",
                                             "arm/aeabi_idivmod.S")]
    def compile_file(task):
        index, source = task
        output = build / (str(index) + ".o")
        flags = ["-include", str(native/"moonlight_compat.h")] if source.suffix != ".S" else []
        if "nanors" in source.parts:
            flags += ["-DXPERIA_NANORS"]
        if source.name == "RtpVideoQueue.c":
            flags += ["-DFEC_VERBOSE"]
        if a.opus in source.parents:
            flags += ["-DOPUS_BUILD", "-DFIXED_POINT", "-DVAR_ARRAYS", "-DDISABLE_FLOAT_API"]
            for directory in ("", "celt", "silk", "silk/fixed"):
                flags += ["-I", str(a.opus/directory)]
        sp.run(args + flags + ["-c", str(source), "-o", str(output)], check=True)
        return output
    with ThreadPoolExecutor(max_workers=8) as workers:
        objects = list(workers.map(compile_file, enumerate(files + crypto + opus + runtime)))
    sp.run(["llvm-ar", "rcs", build/"libvendor.a", *objects[len(files):]], check=True)
    sp.run(["clang", "--target=armv7a-linux-androideabi10", "--sysroot=" + str(a.sysroot),
            "-nostdlib", "-shared", "-fuse-ld=" + str(a.lld),
            "-Wl,--hash-style=sysv,--no-undefined,--gc-sections,--exclude-libs,ALL,-soname,libxperiamoonlight.so",
            "-o", apk_libs/"libxperiamoonlight.so", *objects[:len(files)], build/"libvendor.a",
            "-lc", "-lm", "-ldl", "-llog"], check=True)


if __name__ == "__main__":
    main()
