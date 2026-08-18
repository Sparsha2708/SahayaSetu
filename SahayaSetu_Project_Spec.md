# SahayaSetu — Disaster Relief Communication Kiosk System

**Project spec for SIH prototype build. Written to be fed to coding agents (Claude Code, Cursor, etc.) for implementation.**

---

## 1. Problem Statement

During disasters (floods, landslides), cellular networks and internet infrastructure collapse. Relief camps/shelters become isolated — unable to report headcount, resource needs, or medical emergencies to government/hospital coordination centers. Rescue teams lose real-time visibility into which shelters need what.

**Real precedent (Kerala Floods 2018):** When telecom infrastructure failed statewide, ~120–300 volunteer ham radio operators self-organized to relay information from affected areas to district control rooms. Operators reported locations of 15,000+ stranded people; over 1,800 rescues resulted from this relay network. The model worked but depended entirely on trained radio operators being present and available — a bottleneck at scale (Kerala's 2018 floods produced 12,300+ relief camps housing 3.4 million people).

**Existing academic work (Stratos, 2026 IJSAT paper):** Proposes LoRa mesh + Raspberry Pi gateway + Wi-Fi captive portal allowing *any civilian* to send SOS messages directly from their phone, with BLE for crowd estimation and TinyML for message prioritization. This solves individual rescue requests but not shelter-level logistics coordination, and open civilian access risks duplicate/unverifiable reports flooding a system precisely when responders have least bandwidth to filter them.

## 2. Our Approach & Core Differentiation

**SahayaSetu digitizes the 2018 ham-radio coordinator model rather than the open-SOS model.**

Core philosophy: during disasters, what's needed is **order and structure, not more raw panic signals**. One trained coordinator per shelter, entering verified structured data, is more useful to rescue teams than hundreds of unverified individual pings. This is a deliberate trade-off — we optimize for **signal quality and actionability**, not maximum reach.

| | SahayaSetu | Stratos (related work) |
|---|---|---|
| Who submits data | Designated shelter coordinator | Any civilian with a phone |
| Data type | Structured (headcount, resource shortfalls, medical needs) | Free-form SOS + location |
| Verification | Coordinator-attested | Unverified, crowdsourced |
| Problem solved | Shelter logistics & resource coordination | Individual rescue requests |
| Positioning | Complementary, not competing — different layer of the same disaster response stack |

## 3. System Architecture

### 3.1 High-level flow
1. A shelter coordinator logs data (headcount, resource needs, medical status) into a **kiosk** at their shelter.
2. The kiosk's local node checks if it has direct internet/signal.
   - If yes → pushes data straight to the central gov/hospital dashboard.
   - If no → broadcasts to nearby kiosk nodes over a local mesh radio (no internet required).
3. Nodes relay data hop-to-hop through the mesh until it reaches a node that *does* have signal (the "gateway" node), which pushes the full accumulated dataset to the dashboard.
4. Dashboard shows each shelter's **last known state**, timestamped — staleness itself is meaningful (tells responders which shelters have gone silent).
5. **Fallback tier:** for shelters with no mesh neighbor in range at all, a physical relay (rescue vehicle/volunteer) manually carries a device between kiosks to sync data.

### 3.2 Two independent "radios" per node — key conceptual point
- **Radio 1 (Wi-Fi/cellular):** tries to reach the internet directly. Down during disaster — this is the failure being designed around.
- **Radio 2 (BLE Mesh, local):** talks to nearby kiosk nodes directly, device-to-device, no infrastructure needed at all. This is what stays alive and carries the data.

### 3.3 Node roles (BLE Mesh)
- **Relay node:** forwards messages toward destination without decoding/acting on them.
- **Proxy/Gateway node:** bridges the BLE mesh to the internet-facing dashboard once it has signal.
- **Low Power node:** kiosk nodes with intermittent power, cached by...
- **Friend node:** supports low-power nodes by holding messages for them.

## 4. Scope: Demo vs. Future

| | Demo (build now) | Future scope (state in pitch, don't build) |
|---|---|---|
| Radio | BLE Mesh (ESP-BLE-MESH on ESP32) — range ~10–30m/hop | LoRa (ESP32 + SX127x module) — range ~3–8km/hop, matches real Kerala shelter spacing (Wayanad district: ~113 camps, avg spacing ~5km) |
| Node count | 3 ESP32 boards (A = shelter, B = relay, C = gateway) | Tens/hundreds of nodes across a district |
| Power | USB power bank | Solar/battery pack |
| Coordinator auth | Simple PIN/ID field | Verified ID system tied to real coordinator roles (ASHA workers, panchayat staff) |

**Why BLE now, LoRa later:** Same ESP32 platform for both — the mesh/relay logic should be written radio-agnostic so swapping BLE for LoRa later is a hardware/driver change, not a rewrite. This is worth architecting deliberately even though LoRa itself isn't being built.

## 5. Hardware List (Minimal Prototype)

| Item | Qty | Purpose |
|---|---|---|
| ESP32-WROOM-32 dev board | 3 | Node A (shelter), Node B (relay), Node C (gateway) |
| USB cables (matching board connector) | 3 | Flash firmware + power |
| USB power banks (or laptop USB ports) | 3 | Power during demo |
| Laptop | 1 | Kiosk input UI + dashboard view |
| Mobile hotspot / Wi-Fi | 1 | Internet for gateway node to reach dashboard |

Estimated cost: ~₹1,000–1,500 (assuming laptop + hotspot already available).

## 6. Software Components to Build

### 6.1 Firmware (ESP32, ESP-IDF, C)
- Base: start from Espressif's official ESP-BLE-MESH example (client/server or "onoff" example) — get provisioning working before writing custom logic.
- Each node: provisioned into the same mesh network, assigned a role (relay / proxy-gateway).
- Custom message payload (keep small — BLE Mesh has payload size limits):
  ```
  {
    shelter_id: string,
    coordinator_id: string,
    headcount: int,
    resource_needs: { water_days_remaining: int, food_days_remaining: int, medical_emergency_count: int },
    verified: bool,
    timestamp: ISO8601
  }
  ```
- Relay behavior: a node with no direct path to gateway should rebroadcast messages it receives (from itself + anything relayed through it) rather than dropping them.
- Gateway node: on detecting internet connectivity, push all queued/received payloads to the backend via HTTP POST.

### 6.2 Kiosk input UI
- Simple web form (HTML/JS) or lightweight app, running on a laptop/tablet connected to its local ESP32 (via USB serial or local Wi-Fi AP hosted by that ESP32).
- Fields: coordinator PIN/ID, headcount, water/food days remaining, medical emergency count.
- On submit: sends structured payload to local ESP32 for mesh transmission.

### 6.3 Backend + Dashboard
- Simple backend (Node.js/Express or Python/Flask) with a small database (SQLite is enough for prototype) receiving POSTs from the gateway node.
- Dashboard: web page listing shelters, most recent data, and "last updated X min ago" staleness indicator per shelter.
- Distinguish coordinator-verified data visually (since this is the trust model of the whole pitch).

## 7. Build Sequence (Recommended Order)

1. **Setup:** Install ESP-IDF, flash factory firmware to confirm all 3 boards work, set up shared GitHub repo.
2. **Prove 2-node BLE Mesh works:** Use Espressif's official example, get 2 boards provisioned and passing a hardcoded message. Timebox 2–3 days — if stuck, fall back to ESP-NOW (simpler, no provisioning step, ~100–200m range).
3. **Add 3rd node, prove relay:** Physically separate A and C so they can't reach each other directly; confirm data only arrives via B. This is the core technical claim of the whole project — get it rock solid.
4. **Define data payload** (can be done in parallel by a non-firmware teammate).
5. **Build kiosk input UI** (can be done in parallel, doesn't need mesh finished).
6. **Build gateway → backend → dashboard** (Wi-Fi/internet push, simple table view).
7. **Integrate end-to-end**, rehearse in the actual physical demo setup (same room, same distances), prepare a backup recorded video in case live hardware fails.

## 8. Open Decisions Still to Make

- Firmware ownership: who on the team is doing ESP-IDF/embedded C work?
- BLE Mesh vs. ESP-NOW: confirm after the Phase 2 timebox — don't lose more than 2–3 days to provisioning issues before falling back.
- Coordinator authentication: hardcoded PIN for demo, or skip entirely and just state it as a design assumption?
- Demo staging: separate laptop per node, or one shared laptop switching between nodes (cheaper but needs clear narration)?

## 9. Naming & Positioning

**Project name: SahayaSetu** ("Sahaya" = aid/help, "Setu" = bridge) — "the bridge of help," evoking the bridge between cut-off shelters and rescue command when the network fails. Ties naturally to the Kerala ham-radio precedent narrative: *"Just as coordinators bridged shelters to control rooms in 2018, SahayaSetu digitizes that bridge."*

---

*This document is intended as a working spec for AI coding agents assisting with implementation. Update Section 8 (Open Decisions) as the team resolves them.*
