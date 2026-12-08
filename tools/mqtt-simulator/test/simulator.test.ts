import { test, before, after } from 'node:test';
import assert from 'node:assert/strict';
import mqtt from 'mqtt';
import { startTestBroker, type TestBroker } from '../../test-utils/index.ts';
import { MqttSimulator } from '../src/index.ts';

let broker: TestBroker;
let received: Array<{ topic: string; payload: string }> = [];
let subscriber: mqtt.MqttClient;

before(async () => {
  broker = await startTestBroker();
  subscriber = mqtt.connect(broker.url, { clientId: 'test-sub' });
  await new Promise<void>((resolve) => subscriber.once('connect', () => resolve()));
  subscriber.on('message', (topic, payload) => {
    received.push({ topic, payload: payload.toString('utf8') });
  });
  await new Promise<void>((resolve) => {
    subscriber.subscribe(
      [
        'spot-telemetry/slots/state',
        'spot-telemetry/gate/event',
        'spot-telemetry/devices/heartbeat',
        'spot-telemetry/gate/command',
      ],
      () => resolve()
    );
  });
});

after(async () => {
  await new Promise<void>((resolve) => subscriber.end(false, {}, () => resolve()));
  await broker.close();
});

test('simulator: publish slots state khi ket noi', async () => {
  received = [];
  const simulator = new MqttSimulator(
    {
      host: broker.host,
      port: broker.port,
      topicPrefix: 'spot-telemetry',
      heartbeatIntervalMs: 50_000,
    },
    {}
  );
  await simulator.start();
  await new Promise((r) => setTimeout(r, 300));

  const slots = received.find((m) => m.topic === 'spot-telemetry/slots/state');
  assert.ok(slots, 'phai co tin slots/state');
  const payload = JSON.parse(slots.payload);
  assert.equal(payload.slots.length, 10);
  assert.equal(typeof payload.free_count, 'number');
  assert.equal(
    payload.free_count,
    payload.slots.filter((s: { occupied: boolean }) => !s.occupied).length
  );
  assert.ok(typeof payload.ts === 'number');

  await simulator.stop();
});

test('simulator: publish heartbeat voi 4 node', async () => {
  received = [];
  const simulator = new MqttSimulator(
    {
      host: broker.host,
      port: broker.port,
      topicPrefix: 'spot-telemetry',
      heartbeatIntervalMs: 50_000,
    },
    {}
  );
  await simulator.start();
  await new Promise((r) => setTimeout(r, 300));

  const hb = received.find((m) => m.topic === 'spot-telemetry/devices/heartbeat');
  assert.ok(hb, 'phai co tin heartbeat');
  const payload = JSON.parse(hb.payload);
  assert.deepEqual(Object.keys(payload.nodes).sort(), [
    'esp32-cam',
    'esp32-p4',
    'esp32-s3',
    'stm32h7',
  ]);

  await simulator.stop();
});

test('simulator: subscribe gate/command va nhan lenh', async () => {
  received = [];
  const commands: unknown[] = [];
  const simulator = new MqttSimulator(
    {
      host: broker.host,
      port: broker.port,
      topicPrefix: 'spot-telemetry',
      heartbeatIntervalMs: 50_000,
    },
    { onCommand: (cmd) => commands.push(cmd) }
  );
  await simulator.start();
  await new Promise((r) => setTimeout(r, 300));

  const publisher = mqtt.connect(broker.url, { clientId: 'test-pub' });
  await new Promise<void>((resolve) => publisher.once('connect', () => resolve()));
  publisher.publish(
    'spot-telemetry/gate/command',
    JSON.stringify({ command_id: 'cmd-1', action: 'OPEN_SERVO', session_id: null }),
    { qos: 1 }
  );

  await new Promise((r) => setTimeout(r, 400));
  assert.equal(commands.length, 1);
  assert.deepEqual(commands[0], {
    command_id: 'cmd-1',
    action: 'OPEN_SERVO',
    session_id: null,
  });

  await new Promise<void>((resolve) => publisher.end(false, {}, () => resolve()));
  await simulator.stop();
});

test('simulator: publish gate event dinh dang dung', async () => {
  received = [];
  const simulator = new MqttSimulator(
    {
      host: broker.host,
      port: broker.port,
      topicPrefix: 'spot-telemetry',
      heartbeatIntervalMs: 50_000,
    },
    {}
  );
  await simulator.start();
  simulator.publishGateEvent({
    direction: 'IN',
    rfidUid: 'A1B2C3D4',
    plate: '51A12345',
    actionTaken: 'OPENED_AUTO',
    sessionId: null,
  });
  await new Promise((r) => setTimeout(r, 300));

  const ev = received.find((m) => m.topic === 'spot-telemetry/gate/event');
  assert.ok(ev, 'phai co tin gate/event');
  const payload = JSON.parse(ev.payload);
  assert.equal(payload.direction, 'IN');
  assert.equal(payload.rfid_uid, 'A1B2C3D4');
  assert.equal(payload.plate, '51A12345');
  assert.equal(payload.action_taken, 'OPENED_AUTO');

  await simulator.stop();
});

test('simulator: setSlot bao cao dung so o trong', () => {
  const simulator = new MqttSimulator(
    { host: broker.host, port: broker.port, topicPrefix: 'spot-telemetry' },
    {}
  );
  simulator.setSlot(3, true);
  simulator.setSlot(7, true);
  const payload = simulator.buildSlotsPayload();
  assert.equal(payload.free_count, 8);
  assert.equal(payload.slots[2]?.occupied, true);
  assert.equal(payload.slots[6]?.occupied, true);
  assert.equal(payload.slots[0]?.occupied, false);
  assert.equal(payload.full, false);
});
