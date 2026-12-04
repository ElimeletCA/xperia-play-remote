#!/bin/sh
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
: "${GINGERBREAD_HEADERS:?Set to a directory containing base/ and core/ Gingerbread headers}"
: "${FIRMWARE_LIBS:?Set to the directory holding library copies read from the R800x}"
: "${ANDROID_SYSROOT:?Set to the API 9 ARM sysroot}"
: "${ELF_LLD:?Set to ld.lld}"
mkdir -p "$here/build/dex/lib/armeabi-v7a"
clang++ --target=armv7a-linux-androideabi10 --sysroot="$ANDROID_SYSROOT" -marm \
    -std=gnu++98 -D__va_list=__builtin_va_list -DLONG_BIT=32 -DHAVE_SYS_UIO_H -O2 -ffreestanding -fPIC -Wno-compound-token-split-by-macro -fno-access-control -fno-rtti -fno-exceptions -fno-stack-protector \
    -nostdlib -shared -fuse-ld="$ELF_LLD" -Wl,--hash-style=sysv,--no-undefined,-soname,libxperiadirect.so \
    -isystem "$GINGERBREAD_HEADERS/cxx" -isystem "$GINGERBREAD_HEADERS/base" -isystem "$GINGERBREAD_HEADERS/core" -isystem "$GINGERBREAD_HEADERS/hw" \
    -isystem "$GINGERBREAD_HEADERS/base/media/stagefright/openmax" \
    -L"$FIRMWARE_LIBS" -L"$ANDROID_SYSROOT/usr/lib" "$here/native/direct.cpp" \
    -lstagefright -lutils -lmedia -lbinder -lsurfaceflinger_client -landroid_runtime \
    -llog -lc -ldl -lstdc++ -o "$here/build/dex/lib/armeabi-v7a/libxperiadirect.so"
