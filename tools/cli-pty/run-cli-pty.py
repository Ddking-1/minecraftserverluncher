"""Drive an interactive CLI in a hidden ConPTY and capture its output.

The three worker CLIs on this machine (free-pi-cli, freecode, freebuff) refuse to
run without a TTY, so they cannot be piped. ConPTY gives them a real terminal
without opening a window, so the user's mouse, focus and active window are never
touched.

Usage:
    python tools/cli-pty/run-cli-pty.py --cmd "npx -y free-pi-cli@latest --src google" \
        --send "Reply with PONG only" --timeout 90

Exit codes: 0 when the process produced output, 2 when it produced none.
"""

from __future__ import annotations

import argparse
import re
import shlex
import sys
import threading
import time

from winpty import PtyProcess

ANSI = re.compile(r"\x1b\[[0-9;?]*[a-zA-Z]|\x1b\][^\x07]*\x07|\x1b[()][A-B]|\r")


def strip_ansi(text: str) -> str:
    return ANSI.sub("", text)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cmd", required=True, help="command line to run in the PTY")
    parser.add_argument("--send", action="append", default=[],
                        help="text to type once the CLI is up (repeatable)")
    parser.add_argument("--send-delay", action="append", type=float, default=[],
                        help="seconds to wait before the matching --send (repeatable)")
    parser.add_argument("--timeout", type=float, default=90.0,
                        help="hard limit for the whole run")
    parser.add_argument("--cols", type=int, default=120)
    parser.add_argument("--rows", type=int, default=40)
    parser.add_argument("--raw", action="store_true", help="keep ANSI escapes")
    args = parser.parse_args()

    argv = shlex.split(args.cmd, posix=False)
    proc = PtyProcess.spawn(argv, dimensions=(args.rows, args.cols))

    chunks: list[str] = []
    lock = threading.Lock()
    done = threading.Event()

    def reader() -> None:
        while True:
            try:
                data = proc.read(4096)
            except EOFError:
                break
            except Exception:
                break
            if not data:
                break
            with lock:
                chunks.append(data)
        done.set()

    thread = threading.Thread(target=reader, daemon=True)
    thread.start()

    started = time.monotonic()
    steps = list(zip(args.send, args.send_delay + [6.0] * len(args.send)))
    next_step = 0
    while time.monotonic() - started < args.timeout:
        elapsed = time.monotonic() - started
        while next_step < len(steps) and elapsed >= steps[next_step][1]:
            proc.write(steps[next_step][0] + "\r")
            next_step += 1
        if done.is_set() and not proc.isalive():
            break
        time.sleep(0.2)

    alive = proc.isalive()
    if alive:
        try:
            proc.terminate(force=True)
        except Exception:
            pass

    with lock:
        output = "".join(chunks)
    text = output if args.raw else strip_ansi(output)

    sys.stdout.write(text)
    sys.stdout.write("\n")
    sys.stdout.write(f"--- alive_at_exit={alive} bytes={len(output)} ---\n")

    return 0 if output.strip() else 2


if __name__ == "__main__":
    raise SystemExit(main())
