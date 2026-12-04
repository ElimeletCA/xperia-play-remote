#!/usr/bin/env python3
"""Run a bounded ADB playback probe and record anonymized host/device observations."""
import argparse
import json
from pathlib import Path
import re
import signal
import subprocess as sp
import tempfile
import time
from bridge import Bridge

ACTIVITY = "org.xperialegacy.remote/.RemoteActivity"


def shell(command):
    return sp.check_output(["adb", "-d", "shell", command], text=True, timeout=8)


def vidc():
    return {line.strip() for line in shell("dmesg").splitlines()
            if re.search(r"msm_vidc_dec.*(?:vid_dec_open|START_DONE|STOP_DONE|error|fail|timeout)", line)}


def sample():
    raw = shell("cat /proc/stat; cat /proc/meminfo; ps")
    lines = raw.splitlines()
    total = next((line.split()[1:9] for line in lines if line.startswith("cpu ")), [])
    result = {"device_cpu": [int(value) for value in total],
              "memfree_kib": int(re.search(r"(?m)^MemFree:\s+(\d+)", raw)[1])}
    names = {"org.xperialegacy.remote", "/system/bin/mediaserver"}
    for line in lines:
        values = line.split()
        if len(values) > 2 and values[-1] in names and values[1].isdigit():
            fields = shell("cat /proc/" + values[1] + "/stat").split(") ", 1)[-1].split()
            if len(fields) > 21:
                result[values[-1]] = {"pid": int(values[1]),
                                      "cpu_ticks": int(fields[11]) + int(fields[12]),
                                      "rss_pages": int(fields[21])}
    return result


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("mode", choices=("mp4", "ts", "hls", "http-hls", "rtsp"))
    parser.add_argument("profile", choices=("360p30", "480p30", "480p60"))
    parser.add_argument("output", type=Path)
    parser.add_argument("--usb", action="store_true")
    args = parser.parse_args()
    if args.usb:
        host = address = "127.0.0.1"
    else:
        net = shell("netcfg")
        interface = next(line.split() for line in net.splitlines() if line.strip().startswith("eth0 "))
        address = interface[2].split("/")[0]
        if address == "0.0.0.0":
            raise SystemExit("El Xperia no tiene IP")
        route = sp.check_output(["route", "-n", "get", address], text=True)
        host_interface = re.search(r"interface:\s*(\S+)", route)[1]
        host = sp.check_output(["ipconfig", "getifaddr", host_interface], text=True).strip()
    result = {"mode": args.mode, "profile": args.profile, "samples": [],
              "transport": "adb-usb-loopback" if args.usb else "wifi"}
    with tempfile.TemporaryFile(mode="w+t") as http_log, tempfile.TemporaryFile(mode="w+t") as android_log:
        command = ["python3", "-u", str(Path(__file__).with_name("serve.py")),
                   "--bind", host, "--xperia", address]
        if args.mode.endswith("hls"):
            command += ["--hls", args.profile]
        if args.mode == "rtsp":
            command += ["--rtsp", args.profile]
        server = sp.Popen(command, stdout=http_log, stderr=http_log)
        logcat = sp.Popen(["adb", "-d", "logcat", "-v", "threadtime", "XperiaRemote:I",
                           "MediaPlayer:W", "OMXCodec:I", "AwesomePlayer:W", "LiveSource:V",
                           "HTTPStream:W", "ARTSPConnection:V", "MyHandler:V", "ARTPConnection:W", "*:S"], stdout=android_log, stderr=android_log, text=True)
        before = set()
        offset = 0
        local_port = None
        bridge = None
        ping = None
        try:
            deadline = time.monotonic() + 16
            port = None
            while time.monotonic() < deadline:
                import os
                lines = os.pread(http_log.fileno(), 4096, 0).decode().splitlines()
                for line in lines:
                    if line.startswith("{") and json.loads(line).get("event") == "ready":
                        port = json.loads(line)["port"]
                if port or server.poll() is not None:
                    break
                time.sleep(.2)
            if not port:
                raise RuntimeError("No se inició el servidor temporal")
            path = {"mp4": "sample.mp4", "ts": args.profile + ".ts",
                    "hls": args.profile + "/live.m3u8", "http-hls": args.profile + "/live.m3u8", "rtsp": "xperia"}[args.mode]
            scheme = {"hls": "httplive", "rtsp": "rtsp"}.get(args.mode, "http")
            before = vidc()
            offset = android_log.seek(0, 2)
            result["baseline"] = sample()
            if not args.usb:
                control = sp.run(["ping", "-c", "8", "-i", ".2", "-W", "900", address],
                                 capture_output=True, text=True, timeout=12)
                result["ping_before"] = [line for line in control.stdout.splitlines()
                                         if "packets transmitted" in line or "stddev" in line]
            if args.usb:
                local_port = int(sp.check_output(
                    ["adb", "-d", "forward", "tcp:0", "tcp:17742"], text=True).strip())
            began = time.monotonic()
            result["launch_host_s"] = round(began, 3)
            result["launch"] = shell(f"am start -W -f 0x34000000 -d xperia://probe/{int(began*1000)} -n {ACTIVITY} --es url {scheme}://{host}:{17741 if args.usb else port}/{path}"
                                     + (" --ez live true" if args.mode != "mp4" else "")
                                     + (" --ez usb true" if args.usb else "")).replace(host, "[endpoint]")
            if args.usb:
                bridge = Bridge(local_port, port)
            times = (2, 4, 7, 10, 13) if args.mode == "mp4" else (2, 4, 7, 10, 14, 18, 23, 28)
            for seconds in times:
                time.sleep(max(0, began + seconds - time.monotonic()))
                stats = sample()
                stats["host_elapsed_s"] = round(time.monotonic() - began, 2)
                result["samples"].append(stats)
                if not args.usb and seconds == 7:
                    ping = sp.Popen(["ping", "-c", "8", "-i", ".2", "-W", "900", address],
                                    stdout=sp.PIPE, stderr=sp.DEVNULL, text=True)
                if len(result["samples"]) in (2, len(times)):
                    result["battery_tenths_c"] = int(re.search(r"temperature:\s*(\d+)",
                                                        shell("dumpsys battery"))[1])
                    if result["battery_tenths_c"] >= 450:
                        result["thermal_stop"] = True
                        break
            result["kernel"] = sorted(vidc() - before)
            result["layout_visible"] = ACTIVITY.split("/")[0] in shell("dumpsys window | grep mCurrentFocus")
            surface = shell("dumpsys SurfaceFlinger")
            result["surface"] = [line.strip() for line in surface.splitlines()
                                 if "xperialegacy" in line or "page flips" in line.lower()]
        finally:
            if ping:
                ping_text = ping.communicate(timeout=6)[0]
                result["ping_during"] = [line for line in ping_text.splitlines()
                                         if "packets transmitted" in line or "stddev" in line]
            shell("input keyevent 4")
            if bridge:
                bridge.stop()
            if local_port:
                sp.run(["adb", "-d", "forward", "--remove", "tcp:" + str(local_port)], check=True)
            logcat.terminate()
            logcat.wait(timeout=4)
            server.send_signal(signal.SIGINT)
            server.wait(timeout=6)
            android_log.seek(offset)
            result["android"] = [re.sub(r"(?:https?|httplive)://[^ ,\]\)]+", "[URL]", line.strip())
                                 for line in android_log if line.strip() and not line.startswith("-")]
            if not args.usb:
                result["android"] = [line.replace(host, "[Mac]").replace(address, "[Xperia]")
                                     for line in result["android"]]
            http_log.seek(0)
            result["http"] = [json.loads(line) for line in http_log if line.startswith("{")]
            args.output.write_text(json.dumps(result, indent=2) + "\n")
            print(args.output.name, result.get("battery_tenths_c"), result.get("thermal_stop", False))


if __name__ == "__main__":
    main()
