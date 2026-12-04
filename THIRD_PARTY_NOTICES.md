# Third-party notices

Xperia Remote is an independent community project. Sony Ericsson, Sony, Qualcomm, Moonlight, and Sunshine do not maintain or endorse it. Their names identify the hardware and projects used for interoperability.

Xperia Remote project code is licensed under GPL-3.0-only. The APK links the GPL-3.0 Moonlight streaming core with the components below. The upstream components retain their own copyrights and terms. The full GPL text is in [LICENSE](LICENSE).

| Component | Version or source | License and scope |
|---|---|---|
| Moonlight common-c | [ff760406382ab819c1d371e954ac6a3de4f9984a](https://github.com/moonlight-stream/moonlight-common-c/tree/ff760406382ab819c1d371e954ac6a3de4f9984a) | GPL-3.0. GameStream transport used by the client. |
| Moonlight ENet fork | [dc2b340ad5014bdda041b331a118410569475e04](https://github.com/cgutman/enet/tree/dc2b340ad5014bdda041b331a118410569475e04) | [MIT notice](LICENSES/enet-MIT.txt). Built into the streaming library. |
| nanors, including its bundled OBL sources | [a9b1636f9c98dbfdd0daeaf6982ccd24d1c30f29](https://github.com/sleepybishop/nanors/tree/a9b1636f9c98dbfdd0daeaf6982ccd24d1c30f29) | [MIT notice](LICENSES/nanors-MIT.txt). Reed–Solomon recovery. |
| Mbed TLS | [e185d7fd85499c8ce5ca2a54f5cf8fe7dbe3f8df](https://github.com/Mbed-TLS/mbedtls/tree/e185d7fd85499c8ce5ca2a54f5cf8fe7dbe3f8df) | Apache-2.0 option of the [upstream dual license](LICENSES/mbedtls.txt). Cryptographic library. |
| Opus | [v1.5.2](https://github.com/xiph/opus/tree/v1.5.2) | [BSD notice](LICENSES/opus-BSD.txt) and [patent notices](LICENSES/opus-patent-notices.txt). Audio decoder. |
| LLVM compiler-rt | [llvmorg-20.1.8](https://github.com/llvm/llvm-project/tree/llvmorg-20.1.8/compiler-rt) | [Apache-2.0 with LLVM exception](LICENSES/compiler-rt.txt). ARM compiler builtins. |
| Android Open Source Project | [Gingerbread platform sources](https://android.googlesource.com/platform/frameworks/base/+/gingerbread/) | Apache-2.0 and file-level notices. Public framework interfaces used for compilation. |
| Sunshine | [Sunshine repository](https://github.com/SunshineStream/Sunshine) | Separate GPL-3.0 host application. The client interoperates with it over GameStream. |
| ViGEmBus | [ViGEmBus repository](https://github.com/nefarius/ViGEmBus) | Optional separate Windows host driver for the Xbox 360 virtual controller. |
| Python `cryptography` and FFmpeg | [cryptography](https://github.com/pyca/cryptography), [FFmpeg](https://ffmpeg.org/legal.html) | Separately installed workstation tools. FFmpeg is optional and used to generate or inspect diagnostic media. |

The Android SDK and NDK packages come from their official distributors. The build uses Android system libraries already present on the R800x. To link on a workstation, generate local link-only stubs from a phone you have access to using [the build instructions](BUILD.md). The published APK includes the project's four native libraries and its Java bytecode. The source distribution excludes the Android SDK packages, stubs generated from the phone, firmware, and the device's Sony and Qualcomm binaries.
