/**
 * In FULL payload cua mot topic MQTT (khong cat 180 ky tu nhu mqtt-live-watch).
 *
 * Dung cho bang chung HIL: can thay ca 10 o slots chu khong chi 5 o dau.
 *
 *   node tools/mqtt-dump.mjs --topic spot-telemetry/slots/state --seconds 12
 */
import process from 'node:process';
import { createRequire } from 'node:module';

const require = createRequire(new URL('../services/mqtt-bridge/package.json', import.meta.url));
const mqtt = require('mqtt');

const args = process.argv.slice(2);
const get = (flag, dflt) => {
  const i = args.indexOf(flag);
  return i >= 0 ? args[i + 1] : dflt;
};

const topicFilter = get('--topic', 'spot-telemetry/#');
const seconds = Number(get('--seconds', '12'));
const url = process.env.MQTT_URL || 'mqtt://mqtt.toolhub.app:1883';
const user = process.env.MQTT_USER || process.env.MQTT_USERNAME;
const pass = process.env.MQTT_PASS || process.env.MQTT_PASSWORD;

const client = mqtt.connect(url, { username: user, password: pass, connectTimeout: 8000, reconnectPeriod: 0 });

client.on('connect', () => client.subscribe(topicFilter, { qos: 1 }));
client.on('message', (topic, payload) => {
  console.log(`[${topic}]`);
  console.log(payload.toString('utf8'));
});
client.on('error', (e) => console.error('MQTT loi:', e.message));

setTimeout(() => {
  client.end(true);
  process.exit(0);
}, seconds * 1000);
