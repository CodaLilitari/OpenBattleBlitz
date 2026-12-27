#!/usr/bin/env python3
"""Play a direct match between two processes and compare their reported state."""
import argparse
from pathlib import Path
import queue
import re
import subprocess
import threading
import time
from itertools import zip_longest


def timeline(output):
    rows = [line for line in output.splitlines()
            if line.startswith(("tick ", "P2 power ", "final "))]
    powers = [row for row in rows if re.fullmatch(r"P2 power \d+", row)]
    result = [row for row in rows if re.fullmatch(r"final \d+ [12] \d+", row)]
    if not powers or len(result) != 1 or rows[-1] != result[0]:
        raise ValueError("Missing remote input or agreed winner\n" + output[-500:])
    finish = int(result[0].split()[1])
    ticks = [int(row.split()[1]) for row in rows
             if re.fullmatch(r"tick \d+ hp \d+ \d+ hash \d+", row)]
    if not ticks or ticks != list(range(120, finish, 120)):
        raise ValueError(f"Incomplete samples before tick {finish}: {ticks}")
    return rows


def compare(host, guest):
    left, right = timeline(host), timeline(guest)
    for first, second in zip_longest(left, right):
        if first != second:
            raise ValueError(f"First unequal observation: host {first!r}, guest {second!r}")
    print("\n".join(left))
    print(f"Both processes agree on {len(left)} observations, including the final score.")


def check(host, game, guest, guest_game, timeout):
    limit = time.monotonic() + timeout

    def remaining():
        return max(0.1, limit - time.monotonic())

    with subprocess.Popen([host, game, "--host"], stdin=subprocess.DEVNULL,
                          stdout=subprocess.PIPE, text=True) as server:
        try:
            lines = queue.Queue()
            threading.Thread(target=lambda: lines.put(server.stdout.readline()), daemon=True).start()
            line = lines.get(timeout=min(30, remaining())).strip()
            match = re.fullmatch(r"PORT ([1-9][0-9]{0,4})", line)
            if not match or int(match[1]) > 65535:
                raise ValueError(f"Invalid loopback listener response {line!r}")
            client = subprocess.run([guest, guest_game, "--join", match[1]],
                                    stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                                    text=True, timeout=remaining())
            if client.returncode:
                raise RuntimeError(f"Guest exited {client.returncode}\n{client.stdout[-500:]}")
            log, _ = server.communicate(timeout=remaining())
            if server.returncode:
                raise RuntimeError(f"Host exited {server.returncode}\n{log[-500:]}")
            compare(log, client.stdout)
        finally:
            if server.poll() is None:
                server.terminate()
                try:
                    server.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    server.kill()
                    server.wait(timeout=5)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", type=Path, help="bb_room_tests")
    parser.add_argument("game", help="Original package as seen by host")
    parser.add_argument("--guest", type=Path, help="Optional second bb_room_tests executable")
    parser.add_argument("--guest-game", help="Same package path as seen by guest, e.g. a Windows path")
    parser.add_argument("--timeout", type=int, default=195)
    args = parser.parse_args()
    check(args.host.resolve(), args.game, (args.guest or args.host).resolve(),
          args.guest_game or args.game, args.timeout)
