#!/usr/bin/env python3
"""
SahayaSetu Serial Bridge  (v2 — Auto-Reconnect Loop)
═══════════════════════════════════════════════════════
Bridges ESP32 USB Serial to Supabase Cloud REST API over HTTPS.

RECONNECT LOGIC:
  ┌─────────────────────────────┐
  │  Try opening COM port       │
  └────────────┬────────────────┘
               │
         Connected?
         ┌─────┴─────┐
        YES          NO
         │            │
         ▼            ▼
    Read line     Wait 2 sec
         │            │
       Error? ────────┘
         │
    Close COM port
         │
    Wait 2 sec
         │
    Try again  ←────────────────┐
                                │
    (runs forever until Ctrl+C) │
    ────────────────────────────┘

Usage:
  python serial-bridge.py --port COM5
  python serial-bridge.py --port COM5 --baud 115200
  python serial-bridge.py --port COM5 --release   # releases port between reads (lets browser reconnect)
"""

import sys
import time
import json
import argparse
import threading

try:
    import serial
except ImportError:
    print("ERROR: pyserial not found. Run: pip install pyserial requests")
    sys.exit(1)

try:
    import requests
except ImportError:
    print("ERROR: requests not found. Run: pip install pyserial requests")
    sys.exit(1)

SUPABASE_URL      = "https://fhgktczuremvbgynelmo.supabase.co"
SUPABASE_ANON_KEY = "sb_publishable_f_jNci2ZW-j_uhe3KQ8ERg_iPaOY5xZ"
SUPABASE_REST_URL = f"{SUPABASE_URL}/rest/v1/telemetry"

SUPABASE_HEADERS = {
    "Content-Type":  "application/json",
    "apikey":        SUPABASE_ANON_KEY,
    "Authorization": f"Bearer {SUPABASE_ANON_KEY}",
    "Prefer":        "return=minimal",
}


def ts():
    """Current timestamp string for log lines."""
    return time.strftime("%H:%M:%S")


def post_to_supabase(payload: dict) -> bool:
    """POST a single telemetry record to Supabase. Returns True on success."""
    try:
        # Supabase REST insert expects an array
        body = [{
            "shelter_id":          payload.get("shelter_id") or payload.get("camp_id", "UNKNOWN"),
            "coordinator_id":      payload.get("coordinator_id", ""),
            "headcount":           int(payload.get("headcount", 0)),
            "water_days":          int(payload.get("water_days", 0)),
            "food_days":           int(payload.get("food_days", 0)),
            "medical_emergencies": int(payload.get("medical_emergencies", 0)),
            "is_verified":         bool(payload.get("is_verified", True)),
            "hop_count":           int(payload.get("hop_count", 0)),
            "relay_path":          payload.get("relay_path", "PythonBridge"),
            "packet_id":           int(payload.get("packet_id", 0)),
            "gateway_mac":         payload.get("gateway_mac", "PYTHON-BRIDGE"),
        }]
        res = requests.post(SUPABASE_REST_URL, json=body, headers=SUPABASE_HEADERS, timeout=8)
        if res.status_code in (200, 201, 204):
            print(f"[{ts()}] [SUPABASE: OK] HTTP {res.status_code} — record ingested successfully.")
            return True
        else:
            print(f"[{ts()}] [SUPABASE: FAIL] HTTP {res.status_code}: {res.text[:200]}")
            return False
    except requests.exceptions.ConnectionError:
        print(f"[{ts()}] [SUPABASE: FAIL] No internet / Supabase unreachable.")
        return False
    except Exception as e:
        print(f"[{ts()}] [SUPABASE: FAIL] {e}")
        return False


def run_bridge(port: str, baud: int, release_mode: bool):
    """
    Main reconnect loop.
    - Opens the COM port.
    - Reads lines until an error occurs.
    - Closes the port, waits, and retries forever.
    - In release_mode: releases the COM port between packets so the
      browser's Web Serial can grab it (useful for demos).
    """
    RETRY_INTERVAL = 2  # seconds between reconnect attempts

    print(f"\n[{ts()}] [BRIDGE] Auto-reconnect loop started on {port} @ {baud} baud.")
    print(f"[{ts()}] [BRIDGE] Supabase target: {SUPABASE_REST_URL}")
    print(f"[{ts()}] [BRIDGE] Press Ctrl+C to stop.\n")

    while True:
        ser = None
        try:
            # ── Step 1: Try to open the COM port ─────────────────────
            print(f"[{ts()}] [BRIDGE] Attempting to open {port}...")
            ser = serial.Serial(port, baud, timeout=1)
            time.sleep(1.5)  # let ESP32 boot-print settle
            print(f"[{ts()}] [BRIDGE] ✅ Connected to {port}! Listening for JSON lines...\n")

            # ── Step 2: Read loop ─────────────────────────────────────
            while True:
                try:
                    raw = ser.readline()
                    if not raw:
                        continue  # timeout, no data — keep polling

                    line = raw.decode("utf-8", errors="ignore").strip()
                    if not line:
                        continue

                    print(f"[{ts()}] [ESP32 RX] {line}")

                    # Only forward complete JSON objects
                    if line.startswith("{") and line.endswith("}"):
                        try:
                            payload = json.loads(line)
                            print(f"[{ts()}] [BRIDGE]  → Forwarding JSON to Supabase...")
                            post_to_supabase(payload)
                        except json.JSONDecodeError:
                            print(f"[{ts()}] [BRIDGE]  → JSON parse failed — skipping line.")

                    # Release mode: close COM between packets so browser can reconnect
                    if release_mode:
                        print(f"[{ts()}] [BRIDGE] [RELEASE MODE] Releasing {port} for 3 sec...")
                        ser.close()
                        time.sleep(3)
                        ser.open()
                        print(f"[{ts()}] [BRIDGE] [RELEASE MODE] Re-acquired {port}.")

                except serial.SerialException as e:
                    print(f"\n[{ts()}] [BRIDGE] ⚠️ Serial read error: {e}")
                    break  # exit read loop → reconnect

                except KeyboardInterrupt:
                    raise  # propagate to outer handler

        except KeyboardInterrupt:
            print(f"\n[{ts()}] [BRIDGE] Ctrl+C received — shutting down.")
            if ser and ser.is_open:
                ser.close()
            sys.exit(0)

        except serial.SerialException as e:
            print(f"[{ts()}] [BRIDGE] ❌ Could not open {port}: {e}")

        except Exception as e:
            print(f"[{ts()}] [BRIDGE] Unexpected error: {e}")

        finally:
            # ── Step 3: Always cleanly close before retry ─────────────
            if ser and ser.is_open:
                try:
                    ser.close()
                    print(f"[{ts()}] [BRIDGE] {port} closed.")
                except Exception:
                    pass

        print(f"[{ts()}] [BRIDGE] Retrying in {RETRY_INTERVAL}s...\n")
        time.sleep(RETRY_INTERVAL)


def main():
    parser = argparse.ArgumentParser(
        description="SahayaSetu ESP32 Serial → Supabase Auto-Reconnect Bridge",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog=__doc__
    )
    parser.add_argument("--port",    required=True,        help="Serial port (e.g. COM5 or /dev/ttyUSB0)")
    parser.add_argument("--baud",    default=115200, type=int, help="Baud rate (default: 115200)")
    parser.add_argument("--release", action="store_true",  help="Release COM port between packets (lets browser reconnect)")
    args = parser.parse_args()

    print("===========================================================")
    print("  SahayaSetu Python Serial Bridge  v2 (Auto-Reconnect)")
    print(f"  Port      : {args.port} @ {args.baud} baud")
    print(f"  Supabase  : {SUPABASE_REST_URL}")
    print(f"  Rel. Mode : {'ON (browser can grab COM)' if args.release else 'OFF'}")
    print("===========================================================")

    run_bridge(args.port, args.baud, args.release)


if __name__ == "__main__":
    main()
