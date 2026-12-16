"""Run inside an isolated test container with video.launch.xml on port 18554."""
import re
import select
import socket
import time

HOST = "127.0.0.1"
URL = "rtsp://127.0.0.1:18554/live"


class Player:
    def __init__(self, port):
        self.control = socket.create_connection((HOST, 18554), timeout=4)
        self.reader = self.control.makefile("rb")
        self.rtp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.rtp.bind((HOST, port))
        self.seq = 0
        self.session = ""
        self.request("DESCRIBE", extra="Accept: application/sdp\r\n")
        setup = self.request("SETUP", URL + "/stream=0",
                             f"Transport: RTP/AVP;unicast;client_port={port}-{port+1}\r\n")
        self.session = re.search(r"Session: ([^;\r\n]+)", setup).group(1)
        self.request("PLAY")

    def request(self, method, url=URL, extra=""):
        self.seq += 1
        if self.session:
            extra += f"Session: {self.session}\r\n"
        msg = f"{method} {url} RTSP/1.0\r\nCSeq: {self.seq}\r\n{extra}\r\n"
        self.control.sendall(msg.encode())
        headers = ""
        while True:
            line = self.reader.readline()
            assert line, method
            if line == b"\r\n":
                break
            headers += line.decode()
        assert "RTSP/1.0 200" in headers, headers
        size = re.search(r"Content-Length: (\d+)", headers, re.I)
        if size:
            self.reader.read(int(size.group(1)))
        return headers

    def disconnect(self):
        self.reader.close()
        self.control.close()


def counts(players, seconds):
    result = [0] * len(players)
    sockets = [p.rtp for p in players]
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        for sock in select.select(sockets, [], [], 0.05)[0]:
            sock.recv(65535)
            result[sockets.index(sock)] += 1
    return result


active = Player(31000)
for i in range(3):
    lost = Player(31002 + i * 2)
    pair = [active, lost]
    assert min(counts(pair, 1)) > 0
    lost.disconnect()  # No TEARDOWN, keep UDP sink open to detect residual traffic.
    counts(pair, 1)
    after = counts(pair, 1)
    print("disconnect", i, after)
    assert after[0] and not after[1], after
    lost.rtp.close()
    active.request("GET_PARAMETER")

silent = Player(31010)
pair = [active, silent]
for i in range(7):
    active.request("GET_PARAMETER")
    sample = counts(pair, 10)
    print("elapsed", (i + 1) * 10, sample)
    assert sample[0] and (i > 4 or sample[1])
assert silent.control.recv(1) == b""
after = counts(pair, 1)
assert after[0] and not after[1], after
active.request("TEARDOWN")
counts(pair, 1)
assert counts(pair, 1) == [0, 0]
print("PASS: shared stream, abrupt disconnect, session expiry, keepalive, teardown")
