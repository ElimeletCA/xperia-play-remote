#!/usr/bin/env python3
"""Controlled Annex-B sample and real-time FFmpeg HTTP on the local LAN."""
import argparse
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
from pathlib import Path
import re
import subprocess as sp
import tempfile
import threading
import time
import uuid

from probe import sample, shell, vidc
from serve import ffmpeg, PROFILES


def temperature():
    return int(re.search(r"temperature:\s*(\d+)", shell("dumpsys battery"))[1])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile", choices=PROFILES)
    parser.add_argument("output", type=Path)
    parser.add_argument("--file", type=Path)
    parser.add_argument("--render-mode", type=int, choices=(0, 1, 2, 3), default=0)
    parser.add_argument("--decode-order", action="store_true",
                        help="Qualcomm decode order for a controlled stream without reordered pictures")
    parser.add_argument("--paced", action="store_true", help="replay the file on the nominal frame clock")
    parser.add_argument("--minimum-buffers", action="store_true")
    parser.add_argument("--credits", type=int, choices=range(4,13),default=0)
    args = parser.parse_args()
    if args.paced and not args.file:
        parser.error("--paced requires a local file")
    if args.decode_order and args.profile not in ("360p30","480p30"):
        parser.error("--decode-order requires a verified stream without reordered pictures at 30 FPS")
    resolution, fps, _ = PROFILES[args.profile]
    width, height = resolution.split("x")
    count = fps * 4
    before = temperature()
    if before >= 450:
        raise SystemExit("Prueba omitida: batería a 45 °C o más")
    log = {"profile": args.profile, "mode": "file" if args.file else "wifi",
           "render_mode": args.render_mode, "decode_order": args.decode_order,
           "paced": args.paced, "minimum_buffers": args.minimum_buffers,
           "credits": args.credits,
           "temperature_before_tenths_c": before, "samples": [], "server": []}
    host = None
    server = None
    handler_thread = None
    remote_folder = None
    sent = log["server"]
    with tempfile.TemporaryFile(mode="w+t") as capture:
        trace = sp.Popen(["adb", "-d", "logcat", "-v", "threadtime",
                           "XperiaOMX:I", "XperiaRemote:I", "OMXCodec:W", "AndroidRuntime:E", "*:S"],
                          stdout=capture, stderr=capture, text=True)
        try:
            time.sleep(.4)
            offset = capture.seek(0, 2)
            original = vidc()
            if args.file:
                folder = "/mnt/sdcard/.xperia-m4"
                shell("mkdir " + folder + " 2>/dev/null")
                candidate = folder + "/" + uuid.uuid4().hex[:12]
                created = shell("mkdir " + candidate + " && echo created")
                if created.strip() != "created":
                    raise RuntimeError("No se creó el directorio de prueba exclusivo")
                remote_folder = candidate
                source = remote_folder + "/" + args.profile + ".h264"
                sp.run(["adb", "-d", "push", str(args.file), source], check=True)
            else:
                remote = next(line.split()[2].split("/")[0] for line in shell("netcfg").splitlines()
                              if line.startswith("eth0 "))
                if remote == "0.0.0.0":
                    raise RuntimeError("El Xperia no tiene dirección Wi-Fi")
                interface = re.search(r"interface:\s*(\S+)",
                    sp.check_output(["route", "-n", "get", remote], text=True))[1]
                host = sp.check_output(["ipconfig", "getifaddr", interface], text=True).strip()

                class Handler(BaseHTTPRequestHandler):
                    def log_message(self, *items):
                        pass

                    def do_GET(self):
                        if self.client_address[0] != remote or self.path != "/avc":
                            self.send_error(404)
                            return
                        self.send_response(200)
                        self.send_header("Content-Type", "video/h264")
                        self.end_headers()
                        start = time.monotonic()
                        total = 0
                        with sp.Popen(ffmpeg(args.profile, live=True) +
                            ["-t", "4", "-f", "h264", "-flush_packets", "1", "pipe:1"],
                            stdout=sp.PIPE, stderr=sp.DEVNULL) as encoder:
                            try:
                                while (block := encoder.stdout.read1(4096)):
                                    self.wfile.write(block)
                                    total += len(block)
                            except (BrokenPipeError, ConnectionResetError):
                                encoder.terminate()
                        sent.append({"bytes_sent": total, "seconds": round(time.monotonic()-start, 3)})

                server = HTTPServer((host, 0), Handler)
                handler_thread = threading.Thread(target=server.serve_forever, daemon=True)
                handler_thread.start()
                source = f"http://{host}:{server.server_port}/avc"
            launch = shell(f"am start -W -f 0x34000000 -d xperia://m4/{time.monotonic_ns()} "
                           "-n org.xperialegacy.remote/.RemoteActivity "
                           f"--es direct {source} --ei width {width} --ei height {height} "
                           f"--ei fps {fps} --ei frames {count} --ei render_mode {args.render_mode}"
                           f" --ez decode_order {'true' if args.decode_order else 'false'}"
                           f" --ez pace_file {'true' if args.paced else 'false'}"
                           f" --ez minimum_buffers {'true' if args.minimum_buffers else 'false'} --ei credits {args.credits}")
            log["launch"] = launch.replace(host, "[Mac]") if host else launch
            start = time.monotonic()
            for due in (1, 2, 3, 4, 5, 7, 9, 12):
                time.sleep(max(0, start + due - time.monotonic()))
                point = sample()
                point["elapsed_s"] = round(time.monotonic() - start, 3)
                point["temperature_tenths_c"] = temperature()
                log["samples"].append(point)
                if point["temperature_tenths_c"] >= 450:
                    log["thermal_stop"] = True
                    shell("am force-stop org.xperialegacy.remote")
                    break
                import os
                text = os.pread(capture.fileno(), 200000, offset).decode(errors="replace")
                if "direct exit=" in text or "direct link_error=" in text:
                    break
            else:
                log["timeout"] = True
                shell("am force-stop org.xperialegacy.remote")
            log["kernel"] = sorted(vidc() - original)
        finally:
            if remote_folder:
                shell("rm " + remote_folder + "/" + args.profile + ".h264 2>/dev/null; rmdir " + remote_folder)
            if server:
                server.shutdown()
                server.server_close()
                handler_thread.join(5)
            trace.terminate()
            trace.wait(timeout=4)
            capture.seek(locals().get("offset", 0))
            log["log"] = [re.sub(r"(?:http://)[^ ,]+", "[URL]", line.strip())
                          for line in capture if ("XperiaOMX" in line or "direct " in line
                                                   or "FATAL EXCEPTION" in line or "OMXCodec" in line)]
            args.output.write_text(json.dumps(log, indent=2) + "\n")
    for entry in log["log"]:
        if "result " in entry or "direct exit" in entry:
            print(entry)


if __name__ == "__main__":
    main()
