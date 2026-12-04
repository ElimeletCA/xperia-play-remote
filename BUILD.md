# Build Xperia Remote

The September-era Android toolchains are not required to run the host helper. The APK build itself targets ARMv7 and Android API 10 and uses an API 9 native sysroot. Start from the release tag to build the beta. The build is reproducible from pinned source components and local SDK and firmware inputs. Your signature and build tool versions can change the resulting bytes.

## Dependencies

Install Git, Python 3, JDK 17, Clang, `llvm-ar`, `llvm-nm`, and `ld.lld`. Obtain `android.jar` for Android 2.3.3 (API 10) through the [Android SDK](https://developer.android.com/studio), Android build-tools 35.0.0, and the ARM API 9 headers and stub libraries in the [Android NDK r9d archive](https://developer.android.com/ndk/downloads/older_releases). These SDK and NDK inputs are locally installed. For the old NDK populate a sysroot with `usr/include` and `usr/lib` from `platforms/android-9/arch-arm/usr`.

Populate the legacy interface header directory with the `include` trees from the Gingerbread branches of [frameworks/base](https://android.googlesource.com/platform/frameworks/base/+/gingerbread/include/), [system/core](https://android.googlesource.com/platform/system/core/+/gingerbread/include/) and [hardware/libhardware](https://android.googlesource.com/platform/hardware/libhardware/+/gingerbread/include/) in its `base/`, `core/`, and `hw/` subdirectories. Use the Android NDK r9 system C++ STL headers for `cxx/`. Stagefright's `openmax` include directory is under `base/media/stagefright/openmax/`.

Obtain the following exact sources. The corresponding-source archive attached to the beta also provides the pinned client library source trees.

```sh
git clone https://github.com/moonlight-stream/moonlight-common-c.git moonlight-common-c
git -C moonlight-common-c checkout ff760406382ab819c1d371e954ac6a3de4f9984a
git -C moonlight-common-c submodule update --init --recursive
git clone https://github.com/Mbed-TLS/mbedtls.git mbedtls
git -C mbedtls checkout e185d7fd85499c8ce5ca2a54f5cf8fe7dbe3f8df
git clone https://github.com/xiph/opus.git opus
git -C opus checkout ddbe48383984d56acd9e1ab6a090c54ca6b735a6
```

Use `compiler-rt/lib/builtins` from [LLVM 20.1.8](https://github.com/llvm/llvm-project/tree/llvmorg-20.1.8/compiler-rt/lib/builtins). The build function lists the ARM division sources it consumes.

## Local system-library stubs

Read the link inputs from your own R800x using ADB. The generated stubs declare exported symbols for linking. The device supplies its regular implementation at runtime.

```sh
mkdir -p firmware-local firmware-stubs
for lib in stagefright utils media binder surfaceflinger_client android_runtime log; do
  adb -d pull "/system/lib/lib${lib}.so" "firmware-local/lib${lib}.so" || exit 1
done
python3 client/tools/firmware_stubs.py firmware-local firmware-stubs \
  --lld "$(command -v ld.lld)" --nm "$(command -v llvm-nm)"
```

Keep `firmware-local`, `firmware-stubs`, and the signing keystore on your workstation. Android system binaries are not part of the source archive or the APK.

## Build and sign

Set `JAVA_HOME` to your JDK 17, and define the following paths for your installation:

| Variable | Path |
|---|---|
| `ANDROID_JAR` | Android API 10 `android.jar` |
| `ANDROID_BUILD_TOOLS` | Directory containing `aapt`, `d8`, `zipalign`, and `apksigner` |
| `ANDROID_SYSROOT` | Legacy ARM sysroot containing `usr/include` and `usr/lib` |
| `ANDROID_ARM_LIBS` | Native API 9 ARM stub library directory |
| `ANDROID_NATIVE_HEADERS` | Native API 9 public headers directory |
| `GINGERBREAD_HEADERS` | Directory containing `base`, `core`, `hw`, and `cxx` |
| `FIRMWARE_LIBS` | Local generated stubs directory |
| `ELF_LLD` | Full path to `ld.lld` |
| `XPERIA_KEYSTORE` | Optional private local JKS path for the development build |

```sh
python3 client/tools/build_moonlight.py \
  --core "$PWD/moonlight-common-c" --mbedtls "$PWD/mbedtls" \
  --opus "$PWD/opus" --runtime /path/to/llvm/compiler-rt/lib/builtins \
  --sysroot "$ANDROID_SYSROOT" --lld "$ELF_LLD"
INCLUDE_MOONLIGHT=1 client/build.sh
```

Output: `artifacts/xperia-remote-m7.apk`. The development script generates a local development key if necessary and verifies the APK with Android v1/JAR signing for API 10. You can install a self-built copy with your own key. An installed copy signed with a different key cannot be updated in place.
