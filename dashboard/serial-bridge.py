#!/usr/bin/env python3
"""
SahayaSetu Serial Bridge (Python Fallback for Safari / Firefox)
Bridges ESP32 USB Serial port to SahayaSetu Backend API over HTTP POST.

Usage:
  python serial-bridge.py --port COM3 --baud 115200 --server http://localhost:3000
"""

import sys
import time
import json
import argparse
import requests

try:
    import serial
except ImportError:
    print("ERROR: pyserial module not found. Install via: pip install pyserial requests")
    sys.exit(1)

def main():
    parser = argparse.ArgumentParser(description="SahayaSetu ESP32 Serial to Backend Bridge")
    parser.add_argument("--port", required=True, help="Serial port (e.g. COM3 or /dev/ttyUSB0)")
    parser.add_argument("--baud", default=115200, type=int, help="Baud rate (default: 115200)")
    parser.add_argument("--server", default="http://localhost:3000", help="Backend server URL")
    args = parser.parse_args()

    url = f"{args.server.rstrip('/')}/api/telemetry"

    print(f"===========================================================")
    print(f"  SahayaSetu Python Serial Bridge")
    print(f"  Listening on Port: {args.port} @ {args.baud} baud")
    print(f"  Target Uplink:    {url}")
    print(f"===========================================================")

    try:
        ser = serial.Serial(args.port, args.baud, timeout=1)
        time.sleep(2)
        print(f"[BRIDGE] Connected to {args.port} successfully!")
    except Exception as e:
        print(f"[BRIDGE] Failed to open serial port {args.port}: {e}")
        sys.exit(1)

    while True:
        try:
            line = ser.readline().decode('utf-8', errors='ignore').strip()
            if not line:
                continue

            print(f"[SERIAL RX] {line}")

            if line.startswith('{') and line.endswith('}'):
                try:
                    payload = json.loads(line)
                    print(f"[BRIDGE] Forwarding JSON payload to backend...")
                    res = requests.post(url, json=payload, timeout=5)
                    if res.status_code in [200, 201]:
                        print(f"[BRIDGE] ✅ Successfully posted to backend: {res.json()}")
                    else:
                        print(f"[BRIDGE] ⚠️ Backend returned status {res.status_code}")
                except json.JSONDecodeError:
                    pass
        except KeyboardInterrupt:
            print("\n[BRIDGE] Exiting serial bridge.")
            break
        except Exception as e:
            print(f"[BRIDGE] Error: {e}")
            time.sleep(1)

if __name__ == "__main__":
    main()
