#!/usr/bin/env python3
"""Probe CBoard UART using read-only state queries at 115200 8N1."""

import argparse
import binascii
import fcntl
import os
import select
import struct
import termios
import time
import tty

argument_parser = argparse.ArgumentParser(description=__doc__)
argument_parser.add_argument("--device", default="/dev/ttyTHS1")
argument_parser.add_argument("--queries", type=int, default=60, choices=range(1, 1001),
                             metavar="1..1000")
arguments = argument_parser.parse_args()
path = arguments.device
queries = arguments.queries
body_type = struct.Struct("<BBIIQB")
session = int.from_bytes(os.urandom(4), "little") or 1
port = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
saved = termios.tcgetattr(port)
pending = bytearray()
total_bytes = 0
reply_count = 0
result_times = []
sample = bytearray()

def driver_counts():
    try:
        counters = fcntl.ioctl(port, 0x545D, bytes(80))
        return struct.unpack("20i", counters)
    except OSError:
        return None

try:
    tty.setraw(port)
    configured = termios.tcgetattr(port)
    configured[2] &= ~getattr(termios, "CRTSCTS", 0)
    configured[2] |= termios.CLOCAL | termios.CREAD
    configured[4] = configured[5] = termios.B115200
    termios.tcsetattr(port, termios.TCSANOW, configured)
    termios.tcflush(port, termios.TCIFLUSH)
    driver_before = driver_counts()
    for query in range(1, queries + 1):
        body = body_type.pack(1, 1, session, query, 0, 0)
        packet = b"\xa5\x5a" + body + struct.pack("<H", binascii.crc_hqx(body, 0xFFFF))
        start = time.monotonic()
        assert os.write(port, packet) == len(packet)
        deadline = start + 0.12
        got_reply = False
        while time.monotonic() < deadline:
            remaining = max(0, deadline - time.monotonic())
            if not select.select([port], [], [], remaining)[0]:
                break
            data = os.read(port, 4096)
            total_bytes += len(data)
            sample += data[:max(0, 64 - len(sample))]
            pending += data
            while len(pending) >= 23:
                payload = pending[2:21]
                if (pending[:2] != b"\xa5\x5a" or
                    binascii.crc_hqx(payload, 0xFFFF) != int.from_bytes(pending[21:23], "little")):
                    del pending[0]
                    continue
                version, kind, cookie, token, revision, ready = body_type.unpack(payload)
                del pending[:23]
                if (version, kind, cookie, token) == (1, 2, session, query) and not got_reply:
                    delay = (time.monotonic() - start) * 1000
                    got_reply = True
                    reply_count += 1
                    result_times.append(delay)
                    print(f"reply {query:2d}: {delay:.2f} ms, ready={bool(ready)}, revision={revision}")
    driver_after = driver_counts()
    if driver_before is not None and driver_after is not None:
        print(f"TTY counters: RX +{driver_after[4] - driver_before[4]}, "
              f"TX +{driver_after[5] - driver_before[5]}, frame +{driver_after[6] - driver_before[6]}")
    print(f"UART {path}: queries={queries} replies={reply_count} total_rx_bytes={total_bytes}")
    if result_times:
        print(f"reply RTT min/mean/max {min(result_times):.2f}/{sum(result_times)/len(result_times):.2f}/{max(result_times):.2f} ms")
    elif sample:
        print(f"first RX bytes: {sample.hex()}")
finally:
    termios.tcsetattr(port, termios.TCSANOW, saved)
    os.close(port)

raise SystemExit(0 if reply_count == queries else 1)
