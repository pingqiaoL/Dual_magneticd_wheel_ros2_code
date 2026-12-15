#!/usr/bin/env python3
"""Run from the CBoard integration overlay inside the Orin container."""

import binascii
import os
import pathlib
import pty
import select
import signal
import struct
import subprocess
import time

from ament_index_python.packages import get_package_prefix
import rclpy
from robot_interfaces.msg import MeasurementReady, ThicknessReading


SYNC = b"\xa5\x5a"
BODY = struct.Struct("<BBIIQB")
FRAME_BYTES = len(SYNC) + BODY.size + 2


def make_frame(kind, session, query, revision, ready):
    body = BODY.pack(1, kind, session, query, revision, ready)
    return SYNC + body + struct.pack("<H", binascii.crc_hqx(body, 0xFFFF))


def main():
    rclpy.init()
    node = rclpy.create_node("cboard_pty_test")
    states = []
    forwarded = []
    node.create_subscription(MeasurementReady, "/cboard/measurement_ready", states.append, 32)
    node.create_subscription(ThicknessReading, "/measurement/thickness", forwarded.append, 64)
    readings = node.create_publisher(ThicknessReading, "/thickness/reading", 64)
    prefix = pathlib.Path(get_package_prefix("measurement_manager")) / "lib/measurement_manager"
    master, slave = pty.openpty()
    tty = os.ttyname(slave)
    processes = []
    pending = bytearray()
    session = 0
    reply_revision = 1
    reply_ready = False
    is_replying = True

    def start(executable, *arguments):
        process = subprocess.Popen([str(prefix / executable), *arguments])
        processes.append(process)
        return process

    def step():
        nonlocal session
        rclpy.spin_once(node, timeout_sec=0.005)
        if select.select([master], [], [], 0)[0]:
            pending.extend(os.read(master, 4096))
        while len(pending) >= FRAME_BYTES:
            if pending[:2] != SYNC:
                del pending[0]
                continue
            packet = bytes(pending[:FRAME_BYTES])
            body = packet[2:-2]
            if binascii.crc_hqx(body, 0xFFFF) != int.from_bytes(packet[-2:], "little"):
                del pending[0]
                continue
            del pending[:FRAME_BYTES]
            version, kind, session_value, query, _, ready_bit = BODY.unpack(body)
            assert version == 1 and kind == 1 and ready_bit == 0
            session = session_value
            if is_replying:
                os.write(master, make_frame(2, session, query, reply_revision, reply_ready))

    def until(condition, timeout=2):
        deadline = time.monotonic() + timeout
        while not condition() and time.monotonic() < deadline:
            step()
        assert condition(), "timed out waiting for expected UART/ROS state"

    def pump(duration):
        deadline = time.monotonic() + duration
        while time.monotonic() < deadline:
            step()

    def sample(sequence, stamp=None):
        reading = ThicknessReading()
        reading.received_at = stamp or node.get_clock().now().to_msg()
        reading.sequence = sequence
        reading.value = 123.4
        reading.finite = True
        readings.publish(reading)

    def last_ready():
        return bool(states and states[-1].ready)

    def event(revision, ready):
        return make_frame(3, session, 0, revision, ready)

    try:
        start("measurement_manager_node", "--ros-args", "-p", "use_cboard_ready:=true")
        link = start("cboard_link_node", "--ros-args", "-p", f"device_path:={tty}")
        until(lambda: session != 0 and states and readings.get_subscription_count() == 1)
        sample(1)
        pump(0.15)
        assert not forwarded, "closed gate forwarded a sample"

        before_first_ready = node.get_clock().now().to_msg()
        invalid = bytearray(event(2, True))
        invalid[-1] ^= 1
        os.write(master, invalid)
        pump(0.12)
        assert not last_ready(), "bad CRC opened the gate"
        is_replying = False
        packet = event(2, True)
        os.write(master, packet[:7])
        pump(0.02)
        assert not last_ready(), "partial frame opened the gate"
        sent_at = time.monotonic()
        os.write(master, packet[7:])
        until(last_ready, timeout=0.18)
        event_ms = (time.monotonic() - sent_at) * 1000
        reply_ready = True
        reply_revision = 2
        is_replying = True
        first_epoch = states[-1].epoch
        sample(2, before_first_ready)
        sample(3)
        until(lambda: any(item.sequence == 3 for item in forwarded))
        assert [item.sequence for item in forwarded] == [3]

        # A missing false frame is repaired by a matched query reply.
        reply_ready = False
        reply_revision = 3
        until(lambda: not last_ready(), timeout=0.28)
        sample(4)
        pump(0.1)
        assert [item.sequence for item in forwarded] == [3]

        # A new ready cycle also rejects buffered samples if both edges were lost.
        reply_ready = True
        reply_revision = 4
        until(last_ready)
        assert states[-1].epoch != first_epoch
        previous_epoch = states[-1].epoch
        before_next_ready = node.get_clock().now().to_msg()
        reply_revision = 6
        until(lambda: last_ready() and states[-1].epoch != previous_epoch)
        sample(5, before_next_ready)
        sample(6)
        until(lambda: any(item.sequence == 6 for item in forwarded))
        assert [item.sequence for item in forwarded] == [3, 6]

        # Simulate cable loss with the tty still present and discard an old-session frame.
        previous_session = session
        is_replying = False
        until(lambda: not last_ready(), timeout=0.42)
        os.write(master, make_frame(3, previous_session, 0, 999, True))
        pump(0.06)
        assert not last_ready()
        sample(7)
        pump(0.1)
        assert [item.sequence for item in forwarded] == [3, 6]
        is_replying = True
        until(lambda: last_ready() and session != previous_session)
        sample(8)
        until(lambda: any(item.sequence == 8 for item in forwarded))

        # Killing the link yields no explicit false message. The manager's lease expires.
        link.kill()
        link.wait(timeout=2)
        pump(0.4)
        sample(9)
        pump(0.15)
        assert [item.sequence for item in forwarded] == [3, 6, 8]
        print(f"PASS: UART split/CRC, lost edge, new epoch, timeout, reconnect and node loss "
              f"(PTY event to ROS {event_ms:.1f} ms)")
    finally:
        for process in reversed(processes):
            if process.poll() is None:
                process.send_signal(signal.SIGINT)
                try:
                    process.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()
        os.close(slave)
        os.close(master)
        node.destroy_node()
        rclpy.shutdown()


if __name__ == "__main__":
    main()
