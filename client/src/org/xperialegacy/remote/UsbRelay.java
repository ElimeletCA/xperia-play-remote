package org.xperialegacy.remote;

import android.util.Log;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicLong;

/** A loopback-only reverse HTTP relay for devices whose adbd predates adb reverse. */
final class UsbRelay {
    private final ServerSocket http;
    private final ServerSocket bridge;
    private final ArrayBlockingQueue<Socket> upstream = new ArrayBlockingQueue<Socket>(12);
    private final AtomicLong incoming = new AtomicLong();
    private volatile boolean closed;

    UsbRelay(int httpPort, int bridgePort) throws IOException {
        http = listener(httpPort);
        try {
            bridge = listener(bridgePort);
        } catch (IOException error) {
            http.close();
            throw error;
        }
        worker(new Runnable() {
            public void run() {
                while (!closed) {
                    try {
                        Socket peer = bridge.accept();
                        if (!upstream.offer(peer)) close(peer);
                    } catch (IOException error) {
                        if (!closed) Log.w("XperiaRemote", "bridge listener stopped");
                        return;
                    }
                }
            }
        });
        worker(new Runnable() {
            public void run() {
                while (!closed) {
                    try {
                        final Socket player = http.accept();
                        worker(new Runnable() {
                            public void run() { join(player); }
                        });
                    } catch (IOException error) {
                        if (!closed) Log.w("XperiaRemote", "HTTP listener stopped");
                        return;
                    }
                }
            }
        });
    }

    private ServerSocket listener(int port) throws IOException {
        ServerSocket server = new ServerSocket();
        server.setReuseAddress(true);
        server.bind(new InetSocketAddress(InetAddress.getByName("127.0.0.1"), port));
        return server;
    }

    private void worker(Runnable task) {
        Thread thread = new Thread(task, "xperia-relay");
        thread.setDaemon(true);
        thread.start();
    }

    private void join(final Socket player) {
        Socket pending = null;
        try {
            pending = upstream.poll(8, TimeUnit.SECONDS);
            if (pending == null) return;
            final Socket host = pending;
            host.setSoTimeout(10000);
            worker(new Runnable() {
                public void run() { transfer(player, host, false); }
            });
            transfer(host, player, true);
        } catch (IOException error) {
            Log.w("XperiaRemote", "relay socket unavailable");
        } catch (InterruptedException error) {
            Thread.currentThread().interrupt();
        } finally {
            close(player);
            close(pending);
        }
    }

    private void transfer(Socket input, Socket output, boolean response) {
        try {
            InputStream reader = input.getInputStream();
            OutputStream writer = output.getOutputStream();
            byte[] buffer = new byte[4096];
            int count;
            while ((count = reader.read(buffer)) != -1) {
                writer.write(buffer, 0, count);
                if (response) incoming.addAndGet(count);
            }
            output.shutdownOutput();
        } catch (IOException error) {
            close(input);
            close(output);
        }
    }

    long bytes() { return incoming.get(); }

    void stop() {
        closed = true;
        try {
            http.close();
            bridge.close();
        } catch (IOException error) {
            Log.w("XperiaRemote", "relay shutdown");
        }
        Socket waiting;
        while ((waiting = upstream.poll()) != null) close(waiting);
    }

    private void close(Socket socket) {
        if (socket != null) {
            try { socket.close(); } catch (IOException error) { /* already closed */ }
        }
    }
}
