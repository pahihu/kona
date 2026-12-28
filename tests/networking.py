#!/usr/bin/env python3
"""Loopback-only IPC and HTTP tests, using the native Kona wire format."""
import contextlib
import os
import socket
import struct
import subprocess
import sys
import threading
import time

K = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "./k")
TIMEOUT = 5


def listen():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    s.listen()
    s.settimeout(TIMEOUT)
    return s


def connect(port):
    s = socket.create_connection(("127.0.0.1", port), timeout=TIMEOUT)
    s.settimeout(TIMEOUT)
    return s


@contextlib.contextmanager
def server(mode, init=None):
    with listen() as s:
        port = s.getsockname()[1]
    command = [K, "-q", mode, "127.0.0.1:" + str(port)]
    import tempfile
    with tempfile.TemporaryDirectory() as tmp:
        if init:
            path = os.path.join(tmp, "init.k")
            with open(path, "w") as f:
                f.write(init + "\n")
            command.append(path)
        p = subprocess.Popen(command, stdin=subprocess.DEVNULL,
                             stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        try:
            for _ in range(100):
                try:
                    with connect(port):
                        break
                except OSError:
                    if p.poll() is not None:
                        raise AssertionError(p.communicate())
                    time.sleep(.025)
            else:
                raise AssertionError("server failed to start")
            yield port
            assert p.poll() is None, "server exited"
        finally:
            p.terminate()
            p.communicate(timeout=TIMEOUT)


def integer(n, endian="<"):
    return struct.pack(endian + "qq", 1, n)


def chars(s, endian="<"):
    return struct.pack(endian + "qq", -3, len(s)) + s + b"\0"


def listing(*xs, endian="<"):
    return struct.pack(endian + "qq", 0, len(xs)) + b"".join(xs)


def frame(payload, kind=1, endian="<"):
    return struct.pack(endian + "B6xBq", int(endian == "<"), kind,
                       len(payload)) + payload


def exact(s, n):
    b = bytearray()
    while len(b) < n:
        part = s.recv(n - len(b))
        assert part, "early EOF"
        b.extend(part)
    return bytes(b)


def receive(s):
    h = exact(s, 16)
    endian = "<" if h[0] else ">"
    return h[7], exact(s, struct.unpack(endian + "q", h[8:])[0]), endian


def expect_int(s, n):
    kind, body, endian = receive(s)
    assert kind == 2 and body == listing(integer(0, endian),
                                         integer(n, endian), endian=endian)


def eof(s):
    try:
        assert s.recv(1) == b""
    except ConnectionResetError:
        pass  # Closing with unread bytes may reset the TCP stream.


def ipc_server():
    with server("-i") as port:
        with connect(port) as s:
            a = frame(chars(b"40+2"))
            b = frame(chars(b"6*7"))
            s.sendall(a[:5])
            time.sleep(.05)
            s.sendall(a[5:20])
            time.sleep(.05)
            # Finish a partial frame with a second frame queued immediately.
            s.sendall(a[20:] + b)
            expect_int(s, 42)
            expect_int(s, 42)
            # Scalar default action used to leave the evaluator mutex locked.
            s.sendall(frame(integer(71)) + frame(chars(b"7+4")))
            expect_int(s, 71)
            expect_int(s, 11)
            # Opposite byte order, including unaligned nested integer.
            s.sendall(frame(integer(91, ">"), endian=">"))
            expect_int(s, 91)
            s.sendall(frame(chars(b"1+`a")))
            kind, body, endian = receive(s)
            assert kind == 2 and body == listing(integer(1, endian), chars(b"type", endian), endian=endian)
            s.sendall(frame(chars(b"1+2")))
            expect_int(s, 3)
            s.sendall(frame(chars(b"z:17"), 0) + frame(chars(b"z")))
            expect_int(s, 17)
            s.sendall(frame(chars(b"_p")))
            expect_int(s, port)
        for malformed in (struct.pack("<B6xBq", 1, 1, -1),
                          struct.pack("<B6xBq", 1, 1, 1 << 40),
                          frame(integer(5), 2),
                          frame(integer(5) + b"x"),
                          frame(struct.pack("<qq", 5, 1) + integer(3))):
            with connect(port) as s:
                s.sendall(malformed)
                eof(s)
        with connect(port) as s:
            s.sendall(frame(chars(b"12+30")))
            expect_int(s, 42)
    with server("-i", ".m.g:{x}") as port:
        with connect(port) as s:
            # One character vector shifts the next integer onto an unaligned
            # address in the serialized list.
            payload = listing(chars(b"xy", ">"), integer(123, ">"), endian=">")
            s.sendall(frame(payload, endian=">"))
            kind, body, endian = receive(s)
            assert kind == 2 and body == listing(integer(0, endian),
                listing(chars(b"xy", endian), integer(123, endian), endian=endian),
                endian=endian)
    print("IPC server: fragmented/coalesced, async, error, endian, hooks, malformed, reconnect PASS")


def fake_server(reply, expression, expected):
    with listen() as listener:
        port = listener.getsockname()[1]
        errors = []
        def worker():
            try:
                with listener.accept()[0] as s:
                    s.settimeout(TIMEOUT)
                    assert receive(s)[0] == 1
                    s.sendall(reply[:19])
                    time.sleep(.05)
                    try:
                        s.sendall(reply[19:])
                    except (ConnectionResetError, BrokenPipeError):
                        if reply[7] == 2:
                            raise
            except BaseException as e:
                errors.append(e)
        t = threading.Thread(target=worker, daemon=True)
        t.start()
        p = subprocess.run([K, "-q", "-x", expression.replace("PORT", str(port))],
                           capture_output=True, timeout=TIMEOUT)
        t.join(TIMEOUT)
        assert not t.is_alive() and not errors, errors
        assert p.returncode == 0 and expected in p.stdout+p.stderr, p
        return p


def ipc_client():
    expr = 'h:3:(`"127.0.0.1";PORT );@[{h 4:x};"1+2";:]'
    fake_server(frame(listing(integer(0), integer(42)), 2), expr, b"42")
    # Keep the error path inside K's trap: remote errors must not block.
    fake_server(frame(listing(integer(1), chars(b"remote-error")), 2), expr, b"remote-error")
    fake_server(frame(integer(1), 2), expr, b"domain")
    fake_server(frame(chars(b"1+2"), 1), expr, b"domain")
    print("IPC client: fragmented response, remote error, malformed/unexpected response PASS")


def http():
    with server("-h", '.m.h:{[a;b] a,b}') as port:
        with connect(port) as s:
            a = b'GET /"quoted" HTTP/1.0'
            b = b"Host: " + b"x"*500
            s.sendall(a[:10])
            time.sleep(.05)
            s.sendall(a[10:] + b"\r\n" + b[:30])
            time.sleep(.05)
            s.sendall(b[30:] + b"\r\n\r\n")
            assert exact(s, len(a+b)) == a+b
            eof(s)
        with connect(port) as s:
            s.sendall(b"A\r\nB\r\n")
            assert exact(s, 2) == b"AB"
            eof(s)
    print("HTTP hook: split lines, literal quotes, long header, reconnect PASS")


def raw_http_client():
    with listen() as listener:
        port = listener.getsockname()[1]
        errors = []
        def worker():
            try:
                with listener.accept()[0] as s:
                    s.settimeout(TIMEOUT)
                    request = bytearray()
                    while not request.endswith(b"\r\n\r\n"):
                        b = s.recv(4096)
                        assert b
                        request.extend(b)
                    assert request == b"GET / HTTP/1.0\r\n\r\n"
                    s.sendall(b"x"*18000)
                    time.sleep(.05)
                    s.sendall(b"y"*18000)
            except BaseException as e:
                errors.append(e)
        t = threading.Thread(target=worker, daemon=True)
        t.start()
        p = subprocess.run([K, "-q", "-x",
            f'#(`"127.0.0.1";{port})4:"GET / HTTP/1.0"'],
            capture_output=True, timeout=TIMEOUT)
        t.join(TIMEOUT)
        assert not t.is_alive() and not errors, errors
        assert p.returncode == 0 and p.stdout.strip() == b"36000", p
    print("Raw HTTP client: response larger than 20 KB, split receive PASS")


if __name__ == "__main__":
    ipc_server()
    ipc_client()
    http()
    raw_http_client()
