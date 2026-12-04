# Physical validation summary

Raw device and network logs were retained locally. This summary contains the public aggregate evidence. See the milestone documents for experimental methods, comparisons and known limitations.

| Test | Public result |
|---|---|
| Device | Sony Ericsson Xperia Play R800x, ARMv7, 512 MB installed, Android 2.3.3 API 10, stock firmware 3.0.1.E.0.88 |
| Decoder | Qualcomm `OMX.qcom.video.decoder.avc`, supported by `msm_vidc_dec` |
| Host | Windows Sunshine, Intel Quick Sync H.264 |
| Audio | Stereo Opus decoded to AudioTrack; audible Windows sound confirmed on device |
| Controller | Windows Xbox 360 virtual controller via ViGEmBus; buttons, triggers and both independent touchpads verified physically |
| M6 native playback | 854×480 H.264 at 4 Mbps; corrected stride 864 for 854 visible pixels; 600/600 renderer submissions; 777 ms median, 885 ms p95 internal latency |
| M7 controlled comparison | Native profile delivered 900/900; 285 ms median, 328 ms p95; 38–39 °C battery-sensor readings in native runs |
| M7 user-approved Edge Surf | 1,800/1,800 renderer submissions over 61.8 seconds, 29.1/s; 279 ms median, 329 ms p95, 553 ms max internal latency |

Internal video latency runs from the fully assembled H.264 access unit on the Xperia to the Binder renderer returning. The result excludes host encoding, networking before assembly, controller transmission and physical LCD presentation. [M7 method and root cause](LATENCY_ROOT_CAUSE.md)

## M8.1 — Extended desktop session on the RX 6800 host

The stock R800x authenticated the Windows Sunshine host and ran the unchanged production profile. One continuous desktop session passed **1,980 frames decoded and submitted to the renderer**. The local OMX initialization took 878 ms. The latency median and p95 were **281 / 329 ms** for the first 900-sample window and **265 / 480 ms** for the next. The battery sensor read 37 °C. The desktop cadence depended on host activity. These counts measure submissions to the firmware renderer.

The Xperia decoded at least 8,000 stereo Opus packets with zero decode errors or concealment during the sampled interval. Controller arrival and stick output returned success on the client. Host-side input, the active encoder backend and gameplay require separate confirmation. See [hidden network recovery](NETWORK_BENCHMARK.md#m81--hidden-network-recovery--recuperación-de-red-oculta).
