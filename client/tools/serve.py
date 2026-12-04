#!/usr/bin/env python3
"""Serve only generated test media to the selected Xperia; no external requests."""
import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import re
import signal
import random
import socket
import subprocess
import tempfile
import time
from urllib.parse import urlsplit

PROFILES = {"360p30": ("640x360", 30, "1M"), "480p30": ("854x480", 30, "2M"),
            "480p60": ("854x480", 60, "4M")}


def ffmpeg(profile, live=False, audio=False):
    size, fps, rate = PROFILES[profile]
    args = ["ffmpeg", "-nostdin", "-v", "error"]
    if live:
        args.append("-re")
    args += ["-f", "lavfi", "-i", f"testsrc2=size={size}:rate={fps}"]
    if audio:
        args += ["-f", "lavfi", "-i", "anullsrc=channel_layout=stereo:sample_rate=44100",
                 "-c:a", "aac", "-b:a", "64k"]
    else:
        args.append("-an")
    return args + ["-c:v", "libx264", "-profile:v", "baseline", "-pix_fmt", "yuv420p",
                   "-preset", "veryfast", "-tune", "zerolatency", "-bf", "0", "-refs", "1",
                   "-g", str(fps), "-sc_threshold", "0", "-b:v", rate, "-maxrate", rate,
                   "-bufsize", rate, "-x264-params", "aud=1:repeat-headers=1"]


class Server(ThreadingHTTPServer):
    daemon_threads = True


def report(**fields):
    print(json.dumps(dict(t_host=round(time.monotonic(), 3), **fields)), flush=True)


def handler(root, allowed):
    class MediaHandler(BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def do_GET(self):
            if self.client_address[0] != allowed:
                self.send_error(403)
                return
            url = urlsplit(self.path)
            path = url.path.lstrip("/")
            live = re.fullmatch(r"(360p30|480p30|480p60)\.ts", path)
            hls = re.fullmatch(r"(360p30|480p30|480p60)/(live\.m3u8|seg\d+\.ts)", path)
            if live:
                self.live(live[1])
            elif path == "sample.mp4" or hls:
                self.file(root / path, path)
            else:
                self.send_error(404)

        def live(self, profile):
            self.send_response(200)
            self.send_header("Content-Type", "video/mp2t")
            self.end_headers()
            report(event="ts_start", profile=profile)
            sent = 0
            with subprocess.Popen(ffmpeg(profile, live=True, audio=True)
                                  + ["-t", "19", "-muxdelay", "0", "-muxpreload", "0",
                                     "-flush_packets", "1", "-f", "mpegts", "pipe:1"],
                                  stdout=subprocess.PIPE) as encoder:
                try:
                    while True:
                        block = encoder.stdout.read1(188 * 32)
                        if not block:
                            break
                        self.wfile.write(block)
                        sent += len(block)
                except (BrokenPipeError, ConnectionResetError):
                    pass
                finally:
                    if encoder.poll() is None:
                        encoder.terminate()
                    report(event="ts_end", profile=profile, bytes_sent=sent)

        def file(self, file, label):
            if not file.is_file():
                report(event="missing", route=label)
                self.send_error(404)
                return
            total = file.stat().st_size
            start, end = 0, total - 1
            raw = self.headers.get("Range")
            if raw:
                match = re.fullmatch(r"bytes=(\d+)-(\d*)", raw)
                if not match:
                    self.send_error(416)
                    return
                start = int(match[1])
                if match[2]:
                    end = min(end, int(match[2]))
                if start > end:
                    self.send_response(416)
                    self.send_header("Content-Range", f"bytes */{total}")
                    self.end_headers()
                    return
            size = end - start + 1
            self.send_response(206 if raw else 200)
            content_type = {"mp4": "video/mp4", "m3u8": "application/vnd.apple.mpegurl",
                            "ts": "video/mp2t"}
            self.send_header("Content-Type", content_type[file.suffix[1:]])
            self.send_header("Content-Length", str(size))
            self.send_header("Accept-Ranges", "bytes")
            if raw:
                self.send_header("Content-Range", f"bytes {start}-{end}/{total}")
            self.end_headers()
            try:
                with file.open("rb") as stream:
                    stream.seek(start)
                    remaining = size
                    while remaining:
                        data = stream.read(min(remaining, 65536))
                        self.wfile.write(data)
                        remaining -= len(data)
                report(event="file", route=label, bytes_sent=size)
            except (BrokenPipeError, ConnectionResetError):
                report(event="client_closed", route=label)

    return MediaHandler


def rtsp(args, root):
    with socket.socket() as candidate:
        candidate.bind((args.bind, args.port))
        port = candidate.getsockname()[1]
    # MediaMTX requires an adjacent even/odd RTP and RTCP pair.
    for _ in range(30):
        rtp = random.randrange(22000, 48100, 2)
        try:
            with socket.socket(type=socket.SOCK_DGRAM) as a, socket.socket(type=socket.SOCK_DGRAM) as b:
                a.bind((args.bind, rtp))
                b.bind((args.bind, rtp + 1))
                break
        except OSError:
            continue
    else:
        raise RuntimeError("No hay puertos UDP contiguos disponibles")
    config = root / "mediamtx.yml"
    config.write_text(f"""readTimeout: 45s
writeTimeout: 15s
rtspAddress: {args.bind}:{port}
rtspTransports: [tcp, udp]
rtpAddress: {args.bind}:{rtp}
rtcpAddress: {args.bind}:{rtp + 1}
rtmp: no
hls: no
webrtc: no
srt: no
moq: no
authInternalUsers:
  - user: any
    ips: [{args.bind}, {args.xperia}]
    permissions:
      - action: publish
        path: xperia
      - action: read
        path: xperia
paths:
  xperia:
""")
    def stop(_signal, _frame):
        raise KeyboardInterrupt
    signal.signal(signal.SIGINT, stop)
    server = subprocess.Popen(["mediamtx", str(config)], stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, text=True)
    encoder = None
    try:
        # The process emits its TCP bind result before a publisher is started.
        for line in server.stdout:
            if "[RTSP]" in line and ("listener opened" in line or "started with listeners" in line):
                break
            if " ERR " in line:
                report(event="rtsp_server_error")
                raise RuntimeError("MediaMTX no abrió RTSP")
        else:
            raise RuntimeError("MediaMTX terminó antes de abrir RTSP")
        progress = root / "progress.txt"
        encoder = subprocess.Popen(ffmpeg(args.rtsp, live=True, audio=True)
                    + ["-t", "42", "-progress", str(progress), "-rtsp_transport", "tcp",
                       "-f", "rtsp", f"rtsp://{args.bind}:{port}/xperia"])
        for line in server.stdout:
            if "is publishing" in line:
                report(event="ready", port=port)
                report(event="rtsp_publish", profile=args.rtsp)
            elif "is reading" in line:
                report(event="rtsp_read", transport="TCP" if "TCP" in line else "UDP")
    finally:
        if encoder and encoder.poll() is None:
            encoder.terminate()
            encoder.wait(timeout=5)
        if encoder and progress.exists():
            frames = re.findall(r"(?m)^frame=(\d+)", progress.read_text())
            if frames:
                report(event="encoder_progress", frames_encoded=int(frames[-1]))
        server.terminate()
        server.wait(timeout=5)

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--bind", required=True)
    parser.add_argument("--xperia", required=True)
    parser.add_argument("--port", type=int, default=0)
    parser.add_argument("--hls", choices=PROFILES)
    parser.add_argument("--rtsp", choices=PROFILES)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="xperia-m3-media-") as directory:
        root = Path(directory)
        if args.rtsp:
            try:
                rtsp(args, root)
            except KeyboardInterrupt:
                pass
            return
        subprocess.run(ffmpeg("360p30") + ["-t", "10", "-movflags", "+faststart",
                                          str(root / "sample.mp4")], check=True)
        encoder = None
        try:
            if args.hls:
                hls = root / args.hls
                hls.mkdir()
                encoder = subprocess.Popen(ffmpeg(args.hls, live=True, audio=True)
                    + ["-t", "40", "-f", "hls", "-hls_time", "1", "-hls_list_size", "0",
                       "-hls_flags", "temp_file", "-hls_segment_filename", str(hls / "seg%03d.ts"),
                       str(hls / "live.m3u8")])
                deadline = time.monotonic() + 12
                while len(list(hls.glob("seg*.ts"))) < 3:
                    if encoder.poll() is not None or time.monotonic() >= deadline:
                        raise RuntimeError("FFmpeg no produjo segmentos HLS")
                    time.sleep(.1)
            with Server((args.bind, args.port), handler(root, args.xperia)) as server:
                report(event="ready", port=server.server_port)
                server.serve_forever()
        finally:
            if encoder and encoder.poll() is None:
                encoder.terminate()
                encoder.wait(timeout=5)


if __name__ == "__main__":
    main()
