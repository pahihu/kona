#!/usr/bin/env python3
"""Desktop IPC qualification without a display; reuse the native wire tests."""
import networking as net
import time
import os
import struct
import subprocess

if not os.path.exists(net.K) and os.path.exists(net.K + ".exe"):
    net.K += ".exe"


def wait_value(s, source, expected):
    for _ in range(100):
        s.sendall(net.frame(net.chars(source)))
        kind, payload, endian = net.receive(s)
        assert kind == 2
        if payload == net.listing(net.integer(0, endian), net.integer(expected, endian), endian=endian):
            return
        time.sleep(.01)
    raise AssertionError(f"unpublished GUI state: {source!r}")

# Exercises fragmented/coalesced, async, error, endian, hooks, malformed,
# reconnect and the outgoing native client against a separate peer.
net.ipc_server()
net.ipc_client()

with net.server("-i") as port:
    conflict = subprocess.run([net.K, "-i", "127.0.0.1:" + str(port)],
                              capture_output=True, timeout=net.TIMEOUT)
    assert conflict.returncode != 0 and b"bind/listen" in conflict.stderr, conflict
    with net.connect(port) as s, net.connect(port) as partial:
        s.sendall(net.frame(net.chars(b"remote:40")))
        net.expect_int(s, 40)
        s.sendall(net.frame(net.chars(b"remote+:2"), 0) +
                  net.frame(net.chars(b"remote")))
        net.expect_int(s, 42)
        s.sendall(net.frame(net.chars(b"`show$`remote"), 0))
        wait_value(s, b"gui_shows", 1)
        s.sendall(net.frame(net.chars(b"`hide$`remote"), 0))
        wait_value(s, b"gui_hides", 1)
        # A partial message must not trigger a GUI refresh and must not
        # prevent another connection from completing a synchronous query.
        s.sendall(net.frame(net.chars(b"gui_turns")))
        kind, payload, endian = net.receive(s)
        assert kind == 2
        turns = struct.unpack(endian + "q", payload[-8:])[0]
        time.sleep(.02)
        msg = net.frame(net.chars(b"20+22"))
        partial.sendall(msg[:5])
        time.sleep(.05)
        s.sendall(net.frame(net.chars(b"gui_turns")))
        net.expect_int(s, turns + 1)
        partial.sendall(msg[5:])
        net.expect_int(partial, 42)
        s.sendall(net.frame(net.chars(b"remote")))
        net.expect_int(s, 42)

# Explicit orderly close: the desktop pump releases peer/frame state.
with net.listen() as sock:
    port = sock.getsockname()[1]
p = subprocess.Popen([net.K, "-i", "127.0.0.1:" + str(port)])
try:
    for _ in range(100):
        try:
            s = net.connect(port)
            break
        except OSError:
            time.sleep(.025)
    else:
        raise AssertionError("desktop listener failed to start")
    with s:
        s.sendall(net.frame(net.chars(b"gui_stop:1")))
        net.expect_int(s, 1)
    assert p.wait(timeout=net.TIMEOUT) == 0
finally:
    if p.poll() is None:
        p.terminate()
        p.wait(timeout=net.TIMEOUT)
with net.listen() as sock:
    port = sock.getsockname()[1]
http = subprocess.run([net.K, "-h", str(port)], capture_output=True, timeout=net.TIMEOUT)
assert http.returncode != 0 and b"HTTP listeners" in http.stderr, http
print("GUI IPC: owning thread, remote display requests, partial-frame idle, bind conflict, close PASS")
