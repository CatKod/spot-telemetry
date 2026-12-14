/**
 * Gui 1 lenh that len `{prefix}/gate/command` (Flow 3 HIL).
 *
 * Dung khi mcp-worker khong chay tren may: publish thang bang MQTT de kiem
 * chung duong S3 -> H7 -> PWM servo tren phan cung that.
 *
 *   node --env-file=.env tools/mqtt-gate-cmd.mjs --action OPEN_SERVO
 *   node --env-file=.env tools/mqtt-gate-cmd.mjs --action CLOSE_SERVO
 */
import process from 'node:process';
import { randomUUID } from 'node:crypto';
import { createRequire } from 'node:module';

const require = createRequire(new URL('../services/mqtt-bridge/package.json', import.meta.url));
const mqtt = require('mqtt');

const args = process.argv.slice(2);
const get = (flag, dflt) => {
  const i = args.indexOf(flag);
  return i >= 0 ? args[i + 1] : dflt;
};

const action = get('--action', 'OPEN_SERVO');
const prefix = process.env.MQTT_TOPIC_PREFIX || 'spot-telemetry';
const url = process.env.MQTT_URL || 'mqtt://mqtt.toolhub.app:1883';
const user = process.env.MQTT_USER || process.env.MQTT_USERNAME;
const pass = process.env.MQTT_PASS || process.env.MQTT_PASSWORD;

const payload = {
  command_id: randomUUID(),
  action,
  issued_by: 'hil-verify',
  ts: Date.now(),
};

const topic = `${prefix}/gate/command`;
const client = mqtt.connect(url, { username: user, password: pass, connectTimeout: 8000, reconnectPeriod: 0 });

client.on('connect', () => {
  client.publish(topic, JSON.stringify(payload), { qos: 1 }, (err) => {
    if (err) console.error('publish loi:', err.message);
    else console.log(`da gui ${topic}: ${JSON.stringify(payload)}`);
    setTimeout(() => {
      client.end(true);
      process.exit(err ? 1 : 0);
    }, 1200);
  });
});
client.on('error', (e) => {
  console.error('MQTT loi:', e.message);
  process.exit(1);
});
