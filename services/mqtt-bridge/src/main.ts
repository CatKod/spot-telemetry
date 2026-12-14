/**
 * Entry point cua MQTT Bridge service.
 *
 * Chay: pnpm --filter @spot-telemetry/mqtt-bridge start
 *
 * Bien moi truong (xem `.env.example`):
 *   MQTT_URL, MQTT_USER, MQTT_PASS, MQTT_TOPIC_PREFIX
 *   SUPABASE_URL, SUPABASE_SERVICE_ROLE_KEY
 */

import dotenv from 'dotenv';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { MqttBridge } from './index.ts';

const __dir = dirname(fileURLToPath(import.meta.url));
dotenv.config({ path: resolve(__dir, '../../../.env') });
dotenv.config();

async function main(): Promise<void> {
  const mqttUrl = process.env.MQTT_URL ?? 'mqtt://127.0.0.1:1883';

  const bridge = new MqttBridge({
    mqttUrl,
    mqttUsername: process.env.MQTT_USER || undefined,
    mqttPassword: process.env.MQTT_PASS || undefined,
    topicPrefix: process.env.MQTT_TOPIC_PREFIX ?? 'spot-telemetry',
    log: (message) => console.log(`[bridge] ${message}`),
  });

  await bridge.start();
  console.log(`[bridge] dang chay. MQTT=${mqttUrl}`);

  const shutdown = async () => {
    console.log('\n[bridge] dang tat...');
    await bridge.stop();
    process.exit(0);
  };

  process.on('SIGINT', shutdown);
  process.on('SIGTERM', shutdown);
}

main().catch((err) => {
  console.error('[bridge] loi:', err);
  process.exit(1);
});
