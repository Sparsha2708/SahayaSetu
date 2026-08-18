# SahayaSetu — Disaster Relief Communication Kiosk System

**SIH Prototype Build — Offline-First Disaster Health & Logistics Network with ESP32 Mesh Relay**

SahayaSetu digitizes the 2018 Kerala flood ham-radio coordinator model. During natural disasters when cellular networks fail, SahayaSetu enables shelter coordinators to log verified headcount, resource shortfalls, and emergency medical data into local field kiosks. The data is relayed across an offline ESP-NOW wireless connection to an internet-connected gateway ESP32, pushing real-time actionable telemetry to a central district command dashboard.

---

## 🏛️ System Architecture (2-Board, 3-Laptop Demo Setup)

```
[Laptop 1: Camp A Field Kiosk] ──(Web Serial)──► [ESP32 Node A (Offline)]
                                                         │
                                                         │ (ESP-NOW Direct Send)
                                                         ▼
[Laptop 2: Camp B Field Kiosk] ──(Web Serial)──► [ESP32 Node B (Gateway)]
                                                         │
                                                         │ (Wi-Fi HTTP POST)
                                                         ▼
[Laptop 3: Server & Command Dashboard] ◄─────────────────┘
```

### Setup Roles

1. **Laptop 1 (Camp A Kiosk)**: Runs `dashboard/kiosk.html` in Chrome/Edge. Sends Camp A shelter JSON over USB Serial to Node A.
2. **ESP32 Node A (Camp A Kiosk Node — Offline)**: Reads Serial JSON $\rightarrow$ transmits payload directly via ESP-NOW to Node B's MAC address.
3. **Laptop 2 (Camp B Kiosk)**: Runs `dashboard/kiosk.html` in Chrome/Edge. Sends Camp B shelter JSON over USB Serial to Node B.
4. **ESP32 Node B (Camp B Kiosk & Gateway Node — Online)**: Connected to demo Wi-Fi / Phone Hotspot. Reads local Camp B Serial JSON AND receives Node A ESP-NOW packets $\rightarrow$ HTTP POSTs both payloads to Laptop 3 over Wi-Fi.
5. **Laptop 3 (Central Command Server & Dashboard)**: Runs `server/server.js` (Express + WebSockets) and hosts `dashboard/index.html` displaying live telemetry from both camps.

---

## 📂 Project Structure

```
SahayaSetu/
├── README.md                            # Complete setup & technical guide
├── SahayaSetu_Project_Spec.md           # Core problem statement & specifications
├── index.html                           # Full interactive Web Simulation Prototype
├── firmware/                            # ESP32 Arduino C++ Firmware Sketches
│   ├── include/
│   │   ├── SahayaProtocol.h             # Protocol payload struct definitions
│   │   └── NetworkConfig.h              # MAC addresses, Wi-Fi SSID/Pass & Server URL placeholders
│   ├── node_a_shelter/
│   │   └── node_a_shelter.ino           # Kiosk Node A sketch (Serial in -> ESP-NOW send)
│   └── node_b_gateway/
│       └── node_b_gateway.ino           # Gateway Node B sketch (Serial in + ESP-NOW recv -> Wi-Fi POST)
├── server/                              # Node.js Express REST & WebSocket Backend
│   ├── package.json
│   ├── server.js                        # Telemetry ingestion server & WebSocket broadcast
│   └── database.json                    # Local database store
└── dashboard/                           # Field Kiosk & Central Command UI
    ├── kiosk.html                       # Field Kiosk Page (Camp Selector + Web Serial)
    ├── index.html                       # District Command Dashboard UI (Live Telemetry + Alerts)
    └── serial-bridge.py                 # Python Web Serial fallback for Safari/Firefox
```

---

## ⚡ Quick Start Guide

### 1. Running the Central Backend & Dashboard (Laptop 3)

```bash
# Navigate to server directory
cd server

# Install dependencies (express, ws, cors)
npm install

# Start the backend server
npm start
```
Open **`http://localhost:3000`** on Laptop 3 to view the Central District Command Dashboard.

---

### 2. Flashing ESP32 Nodes (Arduino IDE)

1. Open Arduino IDE and install **ESP32 Board Support** (`Tools > Board > Boards Manager > esp32`).
2. Install **ArduinoJson** library (`Tools > Manage Libraries > ArduinoJson`).
3. Print Node B's MAC address to Serial Monitor on startup via `WiFi.macAddress()`.
4. Update `firmware/include/NetworkConfig.h` with Node B's physical MAC address, your Wi-Fi hotspot details, and Laptop 3's backend IP URL.
5. Flash the sketches:
   - Node A (Camp A Kiosk): `firmware/node_a_shelter/node_a_shelter.ino`
   - Node B (Camp B Gateway): `firmware/node_b_gateway/node_b_gateway.ino`

---

### 3. Running Kiosk UI on Laptop 1 & Laptop 2

1. Open `http://<LAPTOP_3_IP>:3000/kiosk.html` (or `dashboard/kiosk.html` locally) in Google Chrome or Edge.
2. On Laptop 1: Select **"Camp A"** in the Camp ID dropdown.
3. On Laptop 2: Select **"Camp B"** in the Camp ID dropdown.
4. Plug ESP32 into USB $\rightarrow$ Click **"🔌 Connect ESP32 Serial"** and select the COM port.
5. Enter shelter metrics and click **"🚀 Transmit Data"**.

---

## 🏆 Demo Staging Checklist

1. **Laptop 1 (Camp A) Test:** Transmit from Laptop 1 $\rightarrow$ Node A $\rightarrow$ ESP-NOW $\rightarrow$ Node B $\rightarrow$ Laptop 3 Backend. Verify `CAMP-A` record appears live on Command Dashboard.
2. **Laptop 2 (Camp B) Test:** Transmit from Laptop 2 $\rightarrow$ Node B (Serial) $\rightarrow$ Wi-Fi $\rightarrow$ Laptop 3 Backend. Verify `CAMP-B` record appears live on Command Dashboard.
