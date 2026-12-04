# Xperia Remote

[Español](README.es.md) · [First beta](https://github.com/ElimeletCA/xperia-play-remote/releases/tag/v0.1.0-beta) · [Build from source](BUILD.md) · [Stock slider findings](SLIDER.md)

Xperia Remote turns a 2011 Sony Ericsson Xperia Play with a broken front touchscreen into a handheld client for streaming PC games. It keeps Android 2.3.3, the original gamepad and both touchpads, and the Qualcomm hardware H.264 decoder. The goal is to make the hardware useful for local game streaming with its original software and controls.

## What works

- Authenticated Sunshine pairing and a desktop or app session using Moonlight common-c.
- H.264 SDR hardware decoding and native 854×480 display output, including the Qualcomm stride and visible-crop correction.
- Stereo Opus audio and remote Xbox-compatible controls. Both touchpads, the D-pad, buttons, and digital triggers worked on the Windows test host with ViGEmBus.
- A lower-latency Qualcomm pipeline and a stable fallback profile.

The launch tool on the workstation pairs with Sunshine and provisions the Xperia over USB ADB. The phone receives video and audio directly over the LAN. Its ARMv7 native code connects Moonlight common-c to Android's Binder OMX interface and the firmware's rendering path. Native Android input events are sent back to Sunshine. The workstation stays outside the media path.

## Requirements and installation

- The physically verified device is **Xperia Play R800x**, Android **2.3.3 (API 10)**, firmware **3.0.1.E.0.88**, ARMv7 and 512 MB of installed RAM. Compatibility with other variants is unverified. The R800x test used the stock, unmodified firmware without root or bootloader unlocking.
- A LAN with the Xperia and a PC running [Sunshine](https://docs.lizardbyte.dev/projects/sunshine/latest/). Windows and Intel Quick Sync were used for the physical beta trial. On Windows, enable controller input and configure the Xbox 360 gamepad with ViGEmBus where available.
- A workstation with USB ADB, Python and `cryptography`. Enable USB debugging on the Xperia and verify access using `adb devices`.

Get the APK and its SHA-256 from the [beta release](https://github.com/ElimeletCA/xperia-play-remote/releases/tag/v0.1.0-beta), or follow [BUILD.md](BUILD.md) to compile it. Install the APK with `adb -d install -r xperia-remote-m7.apk`. Updates require an APK signed with the same key as the installed copy.

Keep the PC and Xperia on the same LAN and leave `Desktop` available in Sunshine. Pair once, enter the PIN shown by the workstation helper into the Sunshine web UI, and then launch:

```sh
python3 -m pip install cryptography
python3 client/tools/sunshine.py HOST_LAN_IP pair
python3 client/tools/sunshine.py HOST_LAN_IP list
python3 client/tools/sunshine.py HOST_LAN_IP launch --profile production
```

The `production` profile selects **854×480, 30 FPS, H.264 SDR at 4 Mbps, four slices and at most four video units in flight**. It uses Qualcomm decode order and the output buffer minimum reported by the component. `--profile stable` keeps the same resolution and bitrate and uses the conventional buffer management. The profile name identifies the tested configuration. This release is a beta.

## Physical beta results

The owner played Microsoft Edge Surf with the Xperia controls over Sunshine and approved the image and response. The R800x delivered **1,800 of 1,800 frames** to the renderer over 61.8 seconds at **29.1 frames/s**. Median internal video latency was **279 ms**, with a **329 ms p95**. These times run from receipt of a complete H.264 unit on the Xperia to the firmware renderer call returning. End-to-end input-to-photon latency and LCD frame cadence were not measured. See [physical validation](VALIDATION.md) and the [latency investigation](LATENCY_ROOT_CAUSE.md).

## Known limitations and roadmap

The beta ends after about **1,800 video units**, roughly one minute with continuous motion. Longer play sessions are pending. Forza Horizon 5 and streaming through AMD AMF are unverified. The next steps are [instrumented 5-, 15-, and 30-minute sessions](EXTENDED_SESSIONS.md), then validation on the AMD host and on additional Xperia Play variants with per-model evidence.

The M8.1 source build passed 1,980 renderer submissions in one desktop session without an artificial frame limit. See [physical validation](VALIDATION.md) and [hidden Wi-Fi recovery](NETWORK_BENCHMARK.md).

The current source supports on-device IPv4 setup, authenticated PIN pairing, the Sunshine application library, and streaming with USB unplugged. Open Settings → Slider to enable the optional shortcut, and turn off auto-start in Sony’s Xperia PLAY settings. Both settings are reversible. During a session, open Xperia Remote’s Options menu to switch input mode, disconnect while leaving the game open, or explicitly end the Sunshine application. The v0.1.0-beta APK uses the host helper. See [M9 validation and limits](M9_AUTONOMY.md).

Autonomous production uses a private playback process and can resume the same running game after a stalled player is replaced. The default remains 854×480 at 30 FPS, H.264 SDR, 4 Mbps, four slices, and four regular input credits, with no artificial session limit. See [Detroit recovery and stability measurements](M9_OPT.md).

## Security and contributing

Use the stock Gingerbread device on a trusted LAN. Keep Sunshine and ADB off the public internet, authenticate pairing, and verify the APK's checksum. The helper stores the client's private identity in `~/.xperia-remote/sunshine`. Keep that directory, Wi-Fi credentials, signing keys, and device identifiers private.

Use [Issues](https://github.com/ElimeletCA/xperia-play-remote/issues) to report a bug, propose a feature, or share a model-specific compatibility result. Include the exact model, firmware, profile and relevant redacted logs. Build and test from the matching source revision before submitting a change.

Xperia Remote is independent of Sony, Qualcomm, Moonlight, and Sunshine. See [GPL-3.0](LICENSE) and [third-party notices](THIRD_PARTY_NOTICES.md).
