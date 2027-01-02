#!/usr/bin/env python3
"""Drive the bus-test firmware over the ST-LINK virtual COM port and log the run.

Usage:
    pip install pyserial
    python bus_test_log.py                 # auto-find the Nucleo, run the i2c suite
    python bus_test_log.py --cmd b         # run the spi suite
    python bus_test_log.py --cmd 2 --cmd 4 # scan then bmi323 over i2c
    python bus_test_log.py --port COM5 --listen 30

Every line is saved to logs/bus-test-<timestamp>.log next to this script.
Exit code is 0 if no FAIL lines were seen, 1 otherwise, so it can gate a checklist.
"""

from __future__ import annotations

import argparse
import sys
import time
from datetime import datetime
from pathlib import Path

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    sys.exit("pyserial missing: pip install pyserial")

# how long to wait after the last line before a command is considered done
IDLE_DONE_S = 3.0
# fault drill runs 20 s, soak tests can take a few seconds
CMD_MAX_S = {"5": 90.0, "6": 30.0, "9": 90.0, "a": 90.0, "b": 90.0, "0": 60.0}


def find_port() -> str:
    for p in list_ports.comports():
        text = f"{p.description} {p.manufacturer or ''} {p.product or ''}".lower()
        if "stlink" in text or "st-link" in text or p.vid == 0x0483:
            return p.device
    names = ", ".join(p.device for p in list_ports.comports()) or "none"
    sys.exit(f"no st-link port found (ports: {names}); pass --port")


def pump(ser: serial.Serial, log, max_s: float, idle_s: float = IDLE_DONE_S,
         resend: bytes | None = None, first_wait: float | None = None) -> list[str]:
    """Print and log lines until the board goes quiet or max_s passes.

    If resend is set, keep re-sending it every 2 s until the board answers.
    The board ignores keys while a test is running, so the first one can get dropped.
    """
    lines: list[str] = []
    buf = b""
    start = last = last_send = time.monotonic()
    got_any = False
    while time.monotonic() - start < max_s:
        if resend and not got_any and time.monotonic() - last_send > 2.0:
            ser.write(resend)
            last_send = time.monotonic()
        chunk = ser.read(ser.in_waiting or 1)
        if chunk:
            got_any = True
            last = time.monotonic()
            buf += chunk
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                line = raw.decode(errors="replace").rstrip("\r")
                stamp = datetime.now().strftime("%H:%M:%S.%f")[:-3]
                print(line)
                log.write(f"{stamp} {line}\n")
                lines.append(line)
        elif got_any and time.monotonic() - last > idle_s:
            break
        elif not got_any and first_wait is not None and time.monotonic() - start > first_wait:
            break
    return lines


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", help="serial port, auto-detected if omitted")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--cmd", action="append", help="menu key to send, repeatable (default: a)")
    ap.add_argument("--listen", type=float, default=0, help="only listen for N seconds, send nothing")
    args = ap.parse_args()

    port = args.port or find_port()
    log_dir = Path(__file__).resolve().parent / "logs"
    log_dir.mkdir(exist_ok=True)
    log_path = log_dir / f"bus-test-{datetime.now():%Y%m%d-%H%M%S}.log"

    seen: list[str] = []
    with serial.Serial(port, args.baud, timeout=0.1) as ser, open(log_path, "w") as log:
        log.write(f"# port {port} baud {args.baud}\n")
        print(f"logging {port} -> {log_path}")

        # let any boot run finish before sending keys
        seen += pump(ser, log, max_s=120.0, idle_s=IDLE_DONE_S, first_wait=2.0)

        if args.listen:
            seen += pump(ser, log, max_s=args.listen, idle_s=args.listen)
        else:
            for cmd in args.cmd or ["a"]:
                log.write(f"# send {cmd}\n")
                ser.write(cmd.encode())
                seen += pump(ser, log, max_s=CMD_MAX_S.get(cmd, 30.0) + 30.0, resend=cmd.encode())

    fails = [l for l in seen if l.startswith("[FAIL]")]
    passes = [l for l in seen if l.startswith("[PASS]")]
    print(f"\n{len(passes)} pass, {len(fails)} fail, log saved to {log_path}")
    for l in fails:
        print("  " + l)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())