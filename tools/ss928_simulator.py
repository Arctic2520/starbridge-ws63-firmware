#!/usr/bin/env python3
# Copyright (c) 2026 Arctic2520
# SPDX-License-Identifier: MIT
"""SS928 Edge Gateway UART JSON Line Simulator for StarBridge WS63 Master Controller.

Allows testing the WS63 Master <-> SLE <-> WS63 Remote Node pipeline directly
from a PC USB-to-UART adapter (115200 8N1) without an SS928 board.

Examples:
    python tools/ss928_simulator.py --port COM5 --cmd status
    python tools/ss928_simulator.py --port COM5 --cmd start --seconds 2 --duration 20 --on-ms 300
    python tools/ss928_simulator.py --port COM5 --cmd stop --task-id sim_task_001
    python tools/ss928_simulator.py --dry-run --cmd start
"""

from __future__ import annotations

import argparse
import json
import sys
import time


def build_payload(args: argparse.Namespace) -> dict:
    now_ms = int(time.time() * 1000)
    if args.cmd == "start":
        period_ms = args.period_ms if args.period_ms > 0 else args.seconds * 1000
        return {
            "type": "sequence_start",
            "seq": args.seq,
            "task_id": args.task_id,
            "src": "ss928",
            "dst": "ws63_master",
            "timestamp": now_ms,
            "data": {
                "target_nodes": [args.node],
                "mode": 1,
                "seconds": args.seconds,
                "duration": args.duration,
                "extraction_mode": args.extraction_mode,
                "led_period_ms": period_ms,
                "led_on_ms": args.on_ms,
                "led_start_delay_ms": args.delay_ms,
            },
        }
    if args.cmd == "stop":
        return {
            "type": "sequence_stop",
            "seq": args.seq,
            "task_id": args.task_id,
            "src": "ss928",
            "dst": "ws63_master",
            "timestamp": now_ms,
            "data": {"reason": "manual_stop"},
        }
    if args.cmd == "emergency_off":
        return {"type": "emergency_off", "seq": args.seq}
    return {"type": "get_status", "seq": args.seq}


def main() -> int:
    parser = argparse.ArgumentParser(description="SS928 UART JSON Line simulator.")
    parser.add_argument("--port", help="Serial port (e.g. COM5 or /dev/ttyUSB0)")
    parser.add_argument("--baud", type=int, default=115200, help="Baud rate (default: 115200)")
    parser.add_argument("--cmd", choices=("start", "stop", "status", "emergency_off", "monitor"),
                        default="status")
    parser.add_argument("--task-id", default="sim_task_001")
    parser.add_argument("--node", default="node_001")
    parser.add_argument("--seq", type=int, default=1)
    parser.add_argument("--seconds", type=int, default=2)
    parser.add_argument("--duration", type=int, default=20)
    parser.add_argument("--period-ms", type=int, default=0)
    parser.add_argument("--on-ms", type=int, default=300)
    parser.add_argument("--delay-ms", type=int, default=0)
    parser.add_argument("--extraction-mode", type=int, default=1)
    parser.add_argument("--listen-sec", type=float, default=6.0,
                        help="Seconds to listen for responses after sending command")
    parser.add_argument("--dry-run", action="store_true",
                        help="Print the formatted JSON line and exit without opening serial port")
    args = parser.parse_args()

    if args.cmd != "monitor":
        line = json.dumps(build_payload(args), separators=(",", ":"), ensure_ascii=False)
        if args.dry_run:
            print(line)
            return 0
    else:
        line = ""

    if not args.port:
        print("ERROR: --port is required unless --dry-run is specified.", file=sys.stderr)
        return 1

    try:
        import serial  # type: ignore
    except ImportError:
        print("ERROR: pyserial is required (`pip install pyserial`).", file=sys.stderr)
        return 1

    with serial.Serial(args.port, baudrate=args.baud, timeout=0.2) as ser:
        if line:
            print(f"[TX] {line}")
            ser.write((line + "\n").encode("utf-8"))

        deadline = time.time() + (3600.0 if args.cmd == "monitor" else args.listen_sec)
        while time.time() < deadline:
            raw = ser.readline()
            if not raw:
                continue
            decoded = raw.decode("utf-8", errors="replace").strip()
            if decoded:
                print(f"[RX] {decoded}")

    return 0


if __name__ == "__main__":
    sys.exit(main())
