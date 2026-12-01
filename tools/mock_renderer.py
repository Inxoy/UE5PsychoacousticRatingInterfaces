#!/usr/bin/env python3
"""
Mock external renderer for PsyRate's OSC backend (no third-party dependencies).

Listens for the messages UE sends (/psy/trial, /psy/prepare, /psy/play, /psy/stop, /psy/param,
/psy/listener/*) and answers /psy/started and /psy/finished like a real renderer would.
Use it to test the OSC pipeline without the lab's renderer, and as a reference for implementing
the protocol in Max/Pd/SuperCollider/your own engine.

    py -3 tools/mock_renderer.py --config Experiments/demo_osc.json
    py -3 tools/mock_renderer.py --listen 9000 --reply 9001 --duration 3

Stimulus durations are taken from the config's "stimuli" table if --config is given.
"""
from __future__ import annotations

import argparse
import json
import socket
import struct
import threading
import time


# ---------------------------------------------------------------- minimal OSC 1.0 codec
def _pad(b: bytes) -> bytes:
    return b + b"\x00" * ((4 - len(b) % 4) % 4)


def _osc_string(s: str) -> bytes:
    return _pad(s.encode("utf-8") + b"\x00")


def encode(address: str, *args) -> bytes:
    tags, payload = ",", b""
    for a in args:
        if isinstance(a, bool):
            tags += "T" if a else "F"
        elif isinstance(a, int):
            tags += "i"
            payload += struct.pack(">i", a)
        elif isinstance(a, float):
            tags += "f"
            payload += struct.pack(">f", a)
        else:
            tags += "s"
            payload += _osc_string(str(a))
    return _osc_string(address) + _osc_string(tags) + payload


def _read_string(data: bytes, i: int) -> tuple[str, int]:
    end = data.index(b"\x00", i)
    s = data[i:end].decode("utf-8", "replace")
    return s, (end + 4) & ~3


def decode(data: bytes) -> list[tuple[str, list]]:
    """Returns a list of (address, args); bundles are flattened."""
    if data.startswith(b"#bundle\x00"):
        out, i = [], 16
        while i < len(data):
            (size,) = struct.unpack(">i", data[i:i + 4])
            out += decode(data[i + 4:i + 4 + size])
            i += 4 + size
        return out
    address, i = _read_string(data, 0)
    tags, i = _read_string(data, i) if i < len(data) else (",", i)
    args = []
    for t in tags[1:]:
        if t == "i":
            args.append(struct.unpack(">i", data[i:i + 4])[0]); i += 4
        elif t == "f":
            args.append(struct.unpack(">f", data[i:i + 4])[0]); i += 4
        elif t == "h":
            args.append(struct.unpack(">q", data[i:i + 8])[0]); i += 8
        elif t == "d":
            args.append(struct.unpack(">d", data[i:i + 8])[0]); i += 8
        elif t == "s":
            s, i = _read_string(data, i); args.append(s)
        elif t == "T":
            args.append(True)
        elif t == "F":
            args.append(False)
        elif t == "b":
            (n,) = struct.unpack(">i", data[i:i + 4]); i += 4
            args.append(data[i:i + n]); i = (i + n + 3) & ~3
    return [(address, args)]


# ---------------------------------------------------------------- renderer
class MockRenderer:
    def __init__(self, listen: int, reply_host: str, reply: int, durations: dict[str, float], default: float,
                 quiet_pose: bool, ack_delay: float):
        self.rx = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.rx.bind(("0.0.0.0", listen))
        self.tx = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.reply_addr = (reply_host, reply)
        self.durations, self.default = durations, default
        self.quiet_pose, self.ack_delay = quiet_pose, ack_delay
        self.current: str | None = None
        self.timer: threading.Timer | None = None
        self.lock = threading.Lock()
        self.pose_count, self.pose_t0, self.last_pose = 0, time.time(), None
        print(f"mock renderer: listening on :{listen}, replying to {reply_host}:{reply}")

    def send(self, address: str, *args):
        self.tx.sendto(encode(address, *args), self.reply_addr)

    def _finish(self, stim: str):
        with self.lock:
            if self.current != stim:
                return
            self.current = None
        self.send("/psy/finished", stim)
        print(f"  <- /psy/finished {stim}")

    def handle(self, address: str, args: list):
        if address.startswith("/psy/listener"):
            self.pose_count += 1
            self.last_pose = (address, args)
            return
        print(f"-> {address} {' '.join(str(a) for a in args)}")
        if address == "/psy/play" and args:
            stim = str(args[0])
            with self.lock:
                if self.timer:
                    self.timer.cancel()
                self.current = stim
            time.sleep(self.ack_delay)
            self.send("/psy/started", stim)
            dur = self.durations.get(stim, self.default)
            self.timer = threading.Timer(dur, self._finish, args=(stim,))
            self.timer.daemon = True
            self.timer.start()
        elif address == "/psy/stop":
            with self.lock:
                if self.timer:
                    self.timer.cancel()
                self.current = None

    def report_pose(self):
        while True:
            time.sleep(2.0)
            dt = time.time() - self.pose_t0
            if self.pose_count and not self.quiet_pose:
                print(f"   head pose: {self.pose_count / dt:5.1f} msg/s, last {self.last_pose}")
            self.pose_count, self.pose_t0 = 0, time.time()

    def run(self):
        threading.Thread(target=self.report_pose, daemon=True).start()
        while True:
            data, _ = self.rx.recvfrom(65536)
            try:
                for address, args in decode(data):
                    self.handle(address, args)
            except Exception as exc:  # keep running on malformed packets
                print("bad packet:", exc)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--config", help="experiment JSON; reads ports and stimulus durations from it")
    ap.add_argument("--listen", type=int, default=None, help="port to listen on (default: config port or 9000)")
    ap.add_argument("--reply-host", default="127.0.0.1")
    ap.add_argument("--reply", type=int, default=None, help="port UE listens on (default: config listenPort or 9001)")
    ap.add_argument("--duration", type=float, default=2.0, help="duration for stimuli without one (s)")
    ap.add_argument("--ack-delay", type=float, default=0.0, help="simulated renderer latency before /started (s)")
    ap.add_argument("--quiet-pose", action="store_true")
    a = ap.parse_args()

    durations, listen, reply = {}, 9000, 9001
    if a.config:
        with open(a.config, encoding="utf-8") as f:
            cfg = json.load(f)
        backend = cfg.get("audioBackend", {})
        listen, reply = backend.get("port", listen), backend.get("listenPort", reply)
        durations = {k: float(v.get("duration", a.duration)) for k, v in cfg.get("stimuli", {}).items()}
    MockRenderer(a.listen or listen, a.reply_host, a.reply or reply, durations, a.duration, a.quiet_pose, a.ack_delay).run()


if __name__ == "__main__":
    main()
