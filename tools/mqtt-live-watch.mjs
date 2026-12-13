/**
 * Kiem tra song: MQTT broker that co dang nhan frame tu ESP32-S3 khong.
 *
 * Dung khi S3 da nap firmware va dang chay trong phong: script subscribe
 * `spot-telemetry/#` trong N giay va in ra moi topic den. Neu co
 * `.../slots/state` va `.../devices/heartbeat` nghia la duong
 * S3 -> broker -> bridge dang thong that, khong phai chi mock.
 *
 * Dung:
 *   node tools/mqtt-live-watch.mjs             # 20 giay
 *   node tools/mqtt-live-watch.mjs --seconds 60
 */
import process from 'node:process';
import { createRequire } from 'node:module';

const require = createRequire(new URL('../services/mqtt-bridge/package.json', import.meta.url));
const mqtt = require('mqtt');

const args = process.argv.slice(2);
const i = args.indexOf('--seconds');
const SECONDS = i >= 0 ? Number(args[i + 1]) : 20;

const url = process.env.MQTT_URL || 'mqtt://mqtt.toolhub.app:1883';
const prefix = process.env.MQTT_TOPIC_PREFIX || 'spot-telemetry';
// Bridge dung MQTT_USER/MQTT_PASS; mot so script khac dung USERNAME/PASSWORD.
const user = process.env.MQTT_USER || process.env.MQTT_USERNAME;
const pass = process.env.MQTT_PASS || process.env.MQTT_PASSWORD;

console.log(`=== nghe ${prefix}/# tren ${url} trong ${SECONDS}s ===`);

const seen = new Map();
const client = mqtt.connect(url, {
  username: user,
  password: pass,
  connectTimeout: 8000,
  reconnectPeriod: 0,
});

client.on('connect', () => {
  console.log('da ket noi broker');
  client.subscribe(`${prefix}/#`, { qos: 1 }, (err) => {
    if (err) {
      console.error('subscribe loi:', err.message);
      process.exit(1);
    }
    console.log('da subscribe, cho frame...');
  });
});

client.on('message', (topic, payload) => {
  const text = payload.toString('utf8');
  seen.set(topic, (seen.get(topic) || 0) + 1);
  const short = text.length > 180 ? `${text.slice(0, 180)}...` : text;
  console.log(`[${topic}] ${short}`);
});

client.on('error', (e) => {
  console.error('MQTT loi:', e.message);
});

setTimeout(() => {
  client.end(true);
  console.log('\n=== tong ket ===');
  if (seen.size === 0) {
    console.log('KHONG co frame nao: S3 chua nap firmware, chua len Wi-Fi, hoac sai prefix.');
    process.exit(2);
  }
  for (const [topic, n] of seen) {
    console.log(`  ${topic}: ${n} frame`);
  }
  process.exit(0);
}, SECONDS * 1000);
