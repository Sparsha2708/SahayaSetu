const express = require('express');
const cors = require('cors');
const http = require('http');
const WebSocket = require('ws');
const path = require('path');
const fs = require('fs');

const app = express();
const PORT = process.env.PORT || 3000;

app.use(cors());
app.use(express.json());

// Serve static dashboard files from dashboard folder
app.use(express.static(path.join(__dirname, '../dashboard')));
app.use(express.static(path.join(__dirname, '..')));

// In-memory data store
let telemetryLog = [];
let shelterState = {};
const DB_FILE = path.join(__dirname, 'database.json');

// Load initial database if exists
if (fs.existsSync(DB_FILE)) {
  try {
    const data = JSON.parse(fs.readFileSync(DB_FILE, 'utf8'));
    telemetryLog = data.telemetryLog || [];
    shelterState = data.shelterState || {};
    console.log(`[SERVER] Loaded ${telemetryLog.length} persistent records from database.json`);
  } catch (err) {
    console.error('[SERVER] Failed to parse database.json:', err.message);
  }
}

function saveDatabase() {
  try {
    fs.writeFileSync(DB_FILE, JSON.stringify({ telemetryLog, shelterState }, null, 2));
  } catch (err) {
    console.error('[SERVER] Database save failed:', err.message);
  }
}

const server = http.createServer(app);
const wss = new WebSocket.Server({ server });

function broadcastWS(event, payload) {
  const msg = JSON.stringify({ event, data: payload, timestamp: new Date().toISOString() });
  wss.clients.forEach(client => {
    if (client.readyState === WebSocket.OPEN) {
      client.send(msg);
    }
  });
}

wss.on('connection', ws => {
  console.log('[SERVER] New WebSocket Dashboard Client Connected');
  ws.send(JSON.stringify({
    event: 'init',
    data: {
      shelters: shelterState,
      recent: telemetryLog.slice(-20)
    }
  }));
});

// Telemetry POST endpoint (hit by ESP32 Gateway Node C or Web Serial Bridge)
app.post('/api/telemetry', (req, res) => {
  const body = req.body;

  if (!body.shelter_id) {
    return res.status(400).json({ error: 'Missing required field: shelter_id' });
  }

  const record = {
    id: Date.now(),
    shelter_id: body.shelter_id || 'UNKNOWN',
    coordinator_id: body.coordinator_id || 'UNKNOWN',
    headcount: Number(body.headcount || 0),
    water_days: Number(body.water_days || 0),
    food_days: Number(body.food_days || 0),
    medical_emergencies: Number(body.medical_emergencies || 0),
    is_verified: body.is_verified === true || body.is_verified === 1,
    hop_count: Number(body.hop_count || 1),
    relay_path: body.relay_path || 'NodeA->NodeC',
    packet_id: Number(body.packet_id || 0),
    received_at: new Date().toISOString()
  };

  telemetryLog.push(record);

  // Update last known state for shelter
  shelterState[record.shelter_id] = {
    shelter_id: record.shelter_id,
    coordinator_id: record.coordinator_id,
    headcount: record.headcount,
    water_days: record.water_days,
    food_days: record.food_days,
    medical_emergencies: record.medical_emergencies,
    is_verified: record.is_verified,
    hop_count: record.hop_count,
    relay_path: record.relay_path,
    last_updated: record.received_at,
    packet_id: record.packet_id
  };

  saveDatabase();
  broadcastWS('telemetry_received', record);

  console.log(`[SERVER] 📥 Telemetry Ingested -> Shelter: ${record.shelter_id} | Headcount: ${record.headcount} | Path: ${record.relay_path}`);

  res.status(201).json({
    status: 'success',
    message: 'Telemetry record ingested successfully',
    record_id: record.id
  });
});

// GET endpoints
app.get('/api/telemetry', (req, res) => {
  res.json({ count: telemetryLog.length, records: telemetryLog });
});

app.get('/api/shelters', (req, res) => {
  const sheltersArray = Object.values(shelterState).map(shelter => {
    const lastSeenMs = new Date() - new Date(shelter.last_updated);
    const stalenessMinutes = Math.floor(lastSeenMs / 60000);
    return {
      ...shelter,
      staleness_minutes: stalenessMinutes,
      is_stale: stalenessMinutes > 15
    };
  });
  res.json({ shelters: sheltersArray });
});

app.get('/api/alerts', (req, res) => {
  const alerts = [];
  const now = new Date();

  Object.values(shelterState).forEach(s => {
    const minsAgo = Math.floor((now - new Date(s.last_updated)) / 60000);

    if (s.medical_emergencies > 0) {
      alerts.push({
        type: 'CRITICAL_MEDICAL',
        level: 'HIGH',
        shelter_id: s.shelter_id,
        message: `🚨 ${s.shelter_id} reports ${s.medical_emergencies} critical medical emergency/emergencies!`
      });
    }

    if (s.water_days <= 1) {
      alerts.push({
        type: 'WATER_SHORTAGE',
        level: 'HIGH',
        shelter_id: s.shelter_id,
        message: `💧 ${s.shelter_id} has <= 1 day of drinking water remaining.`
      });
    }

    if (s.food_days <= 1) {
      alerts.push({
        type: 'FOOD_SHORTAGE',
        level: 'MEDIUM',
        shelter_id: s.shelter_id,
        message: `🍞 ${s.shelter_id} has <= 1 day of food remaining.`
      });
    }

    if (minsAgo > 15) {
      alerts.push({
        type: 'STALE_NODE',
        level: 'MEDIUM',
        shelter_id: s.shelter_id,
        message: `📡 ${s.shelter_id} went SILENT! No mesh ping received for ${minsAgo} minutes.`
      });
    }
  });

  res.json({ alert_count: alerts.length, alerts });
});

// Patient Record Cloud Ingestion (Path A: Direct Kiosk -> Cloud Server Sync)
let patientRecordsStore = [];

app.post('/api/patients', (req, res) => {
  const body = req.body;
  const newRecords = Array.isArray(body.records) ? body.records : [body];

  newRecords.forEach(r => {
    patientRecordsStore.push({
      ...r,
      synced_at: new Date().toISOString()
    });
  });

  console.log(`[SERVER] ☁️ Path A Cloud Sync Ingested ${newRecords.length} patient registration record(s). Total: ${patientRecordsStore.length}`);
  res.status(201).json({ status: 'success', synced_count: newRecords.length });
});

app.get('/api/patients', (req, res) => {
  res.json({ count: patientRecordsStore.length, records: patientRecordsStore });
});

app.get('/health', (req, res) => {
  res.json({ status: 'ok', uptime: process.uptime(), timestamp: new Date().toISOString() });
});

server.listen(PORT, () => {
  console.log(`
===========================================================
  SahayaSetu Backend & Dashboard Server Active
  HTTP Server: http://localhost:${PORT}
  WebSocket:   ws://localhost:${PORT}
  API Base:    http://localhost:${PORT}/api/telemetry
===========================================================
  `);
});
