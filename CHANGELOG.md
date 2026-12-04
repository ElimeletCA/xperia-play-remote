# Changelog

## Unreleased — M9

- Added on-device Sunshine server selection, authenticated PIN pairing, a game library with artwork and local stream startup. Desktop started on the R800x with USB unplugged.
- Added an optional left-pad Y inversion, confirmed in Windows controller properties.

## v0.1.0-beta

- First public preview, corresponding to the physically tested M7 client.
- Authenticated Sunshine pairing, H.264 over Moonlight, stereo Opus audio, and Xbox-compatible input through ViGEmBus on Windows.
- Native 854×480 output with corrected Qualcomm buffer geometry and a four-unit admission limit. The production profile uses 30 FPS, H.264 SDR, 4 Mbps, and four slices.
- Microsoft Edge Surf trial on the R800x delivered all 1,800 frames at 29.1 frames/s. Internal video latency was 279 ms median and 329 ms p95.
- A session ends after approximately 1,800 video units, around one minute with continuous motion. Only the R800x has been physically validated. Forza Horizon 5 and AMD AMF are pending.
- The public APK is a clean rebuild of M7. All four native libraries match the trial binary and the executable code of all 24 shared Java classes matches. The clean build removes an unreferenced stale generated class.
