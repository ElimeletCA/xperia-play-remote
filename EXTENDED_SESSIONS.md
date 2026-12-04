# Extended-session validation plan

On main, production has no frame budget. Android Back ends the session. The timed options below retain explicit diagnostic budgets, and the stable profile retains its short default.


The `v0.1.0-beta` tag and its APK remain limited to 1,800 access units. The limit is a client diagnostic budget. The launch tool sends the budget to Android, the native source counts submitted units and signals end of stream at the limit, then drains and closes the OMX and Sunshine session. The provisioning helper finishes immediately after handing off configuration and the host has no 1,800-unit requirement.

Main adds an explicit `--session-minutes 5|15|30` option for named profiles. It changes only the frame budget to 9,000, 27,000, or 54,000 units. The validated production settings and the default short budget stay the same. These are approximate wall-clock durations at a continuous 30 FPS. Use Android Back to end an extended session early. If the host is idling and sends fewer pictures, the session can run longer than its nominal duration.

## Before a trial

1. Coordinate the trial with the owner. Keep the laptop host and the original firmware on the Xperia. Leave the RX 6800 for the later AMD AMF test.
2. Build `main` using [BUILD.md](BUILD.md). Use `XPERIA_APK_OUTPUT="$PWD/artifacts/xperia-remote-extended-test.apk"` on the `client/build.sh` command to give the test APK its own filename. The tagged public APK does not accept an extended budget.
3. Use the published production profile as the control. Keep a moving desktop pattern or an active game visible for the timed part. Photographing or recording the Xperia is unnecessary. Ask the owner to check the screen, audio, and controller periodically.
4. Take initial CPU, memory, and battery readings. Stop with Android Back if the battery sensor reaches 45 °C or the video stalls.

```sh
python3 client/tools/sunshine.py HOST_LAN_IP launch --profile production --session-minutes 5
# Run the 15- and 30-minute variants only after reviewing the shorter trials.
```

## Evidence for each duration

- Keep a filtered `adb -d logcat -s XperiaOMX XperiaSunshine XperiaRemote` capture locally. Record connect and disconnect, stage failures, credit fallback, stereo Opus decode, controller input, IDR requests and FEC events.
- Sample CPU ticks and memory with `client/tools/probe.py`'s `sample()` function, and battery temperature with `adb -d shell dumpsys battery`, at the beginning and about every 30 seconds. Record process restarts and RSS for the app and `mediaserver`. Compare intervals within a single process lifetime.
- Compare cumulative received, decoded and renderer-submitted pictures at matching checkpoints. Record cases where a low-motion source sends fewer pictures and distinguish transport gaps from decoded frame loss.
- Compare internal latency `live_latency_window` summaries near the beginning, middle and end. Each full window contains 900 samples from complete access-unit reception to the renderer's return. The more detailed OMX phase trace remains bounded to the first 1,800 inputs. Both metrics end before physical presentation at the LCD.
- Verify audible sound, both pads, buttons and triggers at the beginning and end. Confirm that Android Back ends the session cleanly and that a new short session starts normally.
- Look for increasing RSS, increasing latency, sustained frame loss, silent audio when the host plays a test sound, stuck controls, and thermal escalation. Review the 5-minute result before moving to 15 minutes, then the 15-minute result before attempting 30 minutes. Share only aggregates or redacted logs.

The extended implementation is opt-in and has not yet completed a coordinated long run on the phone.
