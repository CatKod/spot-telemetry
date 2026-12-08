/**
 * Entry point cua MQTT Simulator.
 *
 * Chay: pnpm sim:mqtt
 * Tu dong tai `.env` neu co.
 */

import 'dotenv/config';
import { MqttSimulator, simulatorOptionsFromEnv } from './index.ts';

async function main(): Promise<void> {
  const options = simulatorOptionsFromEnv();
  const simulator = new MqttSimulator(options, {
    onLog: (message) => console.log(`[sim] ${message}`),
  });

  await simulator.start();
  console.log(
    `[sim] dang chay. Topic prefix: ${options.topicPrefix}. Ctrl+C de dung.`
  );

  const shutdown = async () => {
    console.log('\n[sim] dang tat...');
    await simulator.stop();
    process.exit(0);
  };

  process.on('SIGINT', shutdown);
  process.on('SIGTERM', shutdown);
}

main().catch((err) => {
  console.error('[sim] loi:', err);
  process.exit(1);
});
