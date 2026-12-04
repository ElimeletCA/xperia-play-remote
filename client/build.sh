#!/bin/sh
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
: "${ANDROID_JAR:?Set ANDROID_JAR to the Android API 10 android.jar}"
: "${ANDROID_BUILD_TOOLS:?Set ANDROID_BUILD_TOOLS to Android build-tools 35.0.0}"
: "${JAVA_HOME:?Set JAVA_HOME to a JDK 17 installation}"
: "${ANDROID_ARM_LIBS:?Set ANDROID_ARM_LIBS to the Android API 9 ARM stub library directory}"
: "${ANDROID_NATIVE_HEADERS:?Set ANDROID_NATIVE_HEADERS to the Android API 9 public header directory}"
: "${ELF_LLD:?Set ELF_LLD to the ld.lld executable}"
: "${XPERIA_KEYSTORE:=$HOME/.android/xperia-remote-m3.keystore}"
export JAVA_HOME
export PATH="$JAVA_HOME/bin:$PATH"
out="$here/build"
mkdir -p "$out/dex/lib/armeabi-v7a" "$here/../artifacts" "$(dirname "$XPERIA_KEYSTORE")"
classes=$(mktemp -d "$out/classes.XXXXXX")
trap 'python3 -c "import shutil, sys; shutil.rmtree(sys.argv[1])" "$classes"' EXIT
"$JAVA_HOME/bin/javac" -source 8 -target 8 -bootclasspath "$ANDROID_JAR" -d "$classes" "$here"/src/org/xperialegacy/remote/*.java
"$JAVA_HOME/bin/jar" cf "$out/classes.jar" -C "$classes" .
"$ANDROID_BUILD_TOOLS/d8" --min-api 10 --lib "$ANDROID_JAR" --output "$out/dex" "$out/classes.jar"
clang --target=armv7a-linux-androideabi10 -marm -Os -ffreestanding -fPIC \
    -fno-stack-protector -nostdlib -shared -fuse-ld="$ELF_LLD" \
    -Wl,--hash-style=sysv,--no-undefined,-soname,libxperiaomx.so \
    -L"$ANDROID_ARM_LIBS" "$here/native/omx_probe.c" -ldl -o "$out/dex/lib/armeabi-v7a/libxperiaomx.so"
clang --target=armv7a-linux-androideabi10 -marm -Os -ffreestanding -fPIC \
    -fno-stack-protector -nostdlib -shared -fuse-ld="$ELF_LLD" \
    -Wl,--hash-style=sysv,--no-undefined,-soname,libxperiapads.so \
    --sysroot="${ANDROID_SYSROOT:?Set ANDROID_SYSROOT}" \
    -I"$here/native/include" -I"$ANDROID_NATIVE_HEADERS" -L"$ANDROID_ARM_LIBS" \
    "$here/native/pads.c" -landroid -lc -o "$out/dex/lib/armeabi-v7a/libxperiapads.so"
"$ANDROID_BUILD_TOOLS/aapt" package -f -M "$here/AndroidManifest.xml" -I "$ANDROID_JAR" -F "$out/unsigned.apk"
(cd "$out/dex" && "$ANDROID_BUILD_TOOLS/aapt" add "$out/unsigned.apk" classes.dex lib/armeabi-v7a/libxperiaomx.so lib/armeabi-v7a/libxperiapads.so >/dev/null)
if [ -n "${GINGERBREAD_HEADERS:-}" ]; then
    "$here/build-direct.sh"
    (cd "$out/dex" && "$ANDROID_BUILD_TOOLS/aapt" add "$out/unsigned.apk" lib/armeabi-v7a/libxperiadirect.so >/dev/null)
fi
if [ "${INCLUDE_MOONLIGHT:-0}" = 1 ]; then
    (cd "$out/dex" && "$ANDROID_BUILD_TOOLS/aapt" add "$out/unsigned.apk" lib/armeabi-v7a/libxperiamoonlight.so >/dev/null)
fi
"$ANDROID_BUILD_TOOLS/zipalign" -f 4 "$out/unsigned.apk" "$out/aligned.apk"
if [ ! -f "$XPERIA_KEYSTORE" ]; then
    "$JAVA_HOME/bin/keytool" -genkeypair -keystore "$XPERIA_KEYSTORE" -storetype JKS \
        -storepass android -keypass android -alias xperia-debug -keyalg RSA -keysize 2048 \
        -validity 3650 -dname 'CN=Xperia Remote Debug'
fi
apk="${XPERIA_APK_OUTPUT:-$here/../artifacts/xperia-remote-m7.apk}"
mkdir -p "$(dirname "$apk")"
"$ANDROID_BUILD_TOOLS/apksigner" sign --ks "$XPERIA_KEYSTORE" --ks-key-alias xperia-debug \
    --ks-pass pass:android --key-pass pass:android --min-sdk-version 10 \
    --v1-signing-enabled true --v2-signing-enabled false --v3-signing-enabled false \
    --v4-signing-enabled false --out "$apk" "$out/aligned.apk"
"$ANDROID_BUILD_TOOLS/apksigner" verify --min-sdk-version 10 --verbose "$apk"
