"""Bridge Mac HTTP to the APK's existing loopback sockets through ADB forward."""
from concurrent.futures import ThreadPoolExecutor
import socket
import threading
import time


class Bridge:
    def __init__(self, forwarded, server):
        self.forwarded = forwarded
        self.server = server
        self.closed = threading.Event()
        self.sockets = set()
        self.lock = threading.Lock()
        self.pool = ThreadPoolExecutor(max_workers=2)
        self.pool.submit(self.run)
        self.pool.submit(self.run)

    @staticmethod
    def send(source, sink):
        try:
            while (data := source.recv(16384)):
                sink.sendall(data)
            sink.shutdown(socket.SHUT_WR)
        except OSError:
            pass

    def watch(self, connection):
        with self.lock:
            if self.closed.is_set():
                raise OSError("bridge stopped")
            self.sockets.add(connection)

    def forget(self, connection):
        with self.lock:
            self.sockets.discard(connection)

    def run(self):
        while not self.closed.is_set():
            try:
                with socket.create_connection(("127.0.0.1", self.forwarded), 2) as device:
                    self.watch(device)
                    try:
                        device.settimeout(20)
                        request = device.recv(16384)
                        if not request:
                            time.sleep(.15)
                            continue
                        with socket.create_connection(("127.0.0.1", self.server), 2) as upstream:
                            self.watch(upstream)
                            try:
                                upstream.sendall(request)
                                upstream.settimeout(20)
                                transfer = threading.Thread(target=self.send, args=(device, upstream), daemon=True)
                                transfer.start()
                                self.send(upstream, device)
                                device.shutdown(socket.SHUT_RDWR)
                                transfer.join(timeout=1)
                            finally:
                                self.forget(upstream)
                    finally:
                        self.forget(device)
            except OSError:
                time.sleep(.15)

    def stop(self):
        self.closed.set()
        with self.lock:
            for connection in self.sockets:
                try:
                    connection.shutdown(socket.SHUT_RDWR)
                except OSError:
                    pass
        self.pool.shutdown(wait=True)
