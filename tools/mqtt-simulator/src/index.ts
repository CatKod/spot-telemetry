/**
 * MQTT Simulator — gia lap `ESP32-S3` (MQTT Gateway trung tam).
 *
 * Muc dich: cho cac luong backend / web / app test duoc NGAY ma khong can
 * phan cung that, theo dung `contracts/mqtt-topics/`.
 *
 * Chay:
 *   pnpm sim:mqtt
 *
 * Bien moi truong (xem `.env.example`):
 *   MQTT_HOST, MQTT_PORT, MQTT_USER, MQTT_PASS, MQTT_TOPIC_PREFIX
 */

import mqtt from 'mqtt';
import type {
  DeviceHeartbeatPayload,
  GateCommandPayload,
  GateEventPayload,
  SlotsStatePayload,
} from '@spot-telemetry/shared-types';

export interface SimulatorOptions {
  host: string;
  port: number;
  username?: string;
  password?: string;
  topicPrefix: string;
  heartbeatIntervalMs?: number;
  slotsIntervalMs?: number;
  slotChangeIntervalMs?: number;
  clientId?: string;
  seed?: number;
}

export interface SimulatorEvents {
  onSlots?: (payload: SlotsStatePayload) => void;
  onGateEvent?: (payload: GateEventPayload) => void;
  onHeartbeat?: (payload: DeviceHeartbeatPayload) => void;
  onCommand?: (payload: GateCommandPayload) => void;
  onLog?: (message: string) => void;
}

const RFID_POOL = ['A1B2C3D4', 'B2C3D4E5', 'C3D4E5F6'];
const PLATE_POOL = ['51A12345', '51B98765', '51C11111', '51D22222'];

/** RNG co seed de test lai duoc. */
function createRandom(seed: number): () => number {
  let state = seed >>> 0 || 1;
  return () => {
    state ^= state << 13;
    state >>>= 0;
    state ^= state >> 17;
    state ^= state << 5;
    state >>>= 0;
    return state / 0xffffffff;
  };
}

export class MqttSimulator {
  private client: mqtt.MqttClient | null = null;
  private heartbeatTimer: NodeJS.Timeout | null = null;
  private slotsTimer: NodeJS.Timeout | null = null;
  private random: () => number;
  private occupied: boolean[] = Array.from({ length: 10 }, () => false);
  private timerStartedAt = Date.now();
  private readonly options: SimulatorOptions;
  private readonly events: SimulatorEvents;

  constructor(options: SimulatorOptions, events: SimulatorEvents = {}) {
    this.options = options;
    this.events = events;
    this.random = createRandom(options.seed ?? 20261208);
  }

  private log(message: string): void {
    this.events.onLog?.(message);
  }

  get topics() {
    const p = this.options.topicPrefix;
    return {
      slots: `${p}/slots/state`,
      gateEvent: `${p}/gate/event`,
      gateCommand: `${p}/gate/command`,
      heartbeat: `${p}/devices/heartbeat`,
    };
  }

  async start(): Promise<void> {
    const url = `mqtt://${this.options.host}:${this.options.port}`;
    this.client = mqtt.connect(url, {
      username: this.options.username,
      password: this.options.password,
      clientId: this.options.clientId ?? `esp32-s3-sim-${Math.floor(this.random() * 1e9)}`,
      reconnectPeriod: 2000,
      clean: true,
    });

    await new Promise<void>((resolve, reject) => {
      const timer = setTimeout(() => reject(new Error('MQTT connect timeout')), 10000);
      this.client!.once('connect', () => {
        clearTimeout(timer);
        resolve();
      });
      this.client!.once('error', (err) => {
        clearTimeout(timer);
        reject(err);
      });
    });

    this.log(`connected to ${url}`);

    this.client.subscribe(this.topics.gateCommand, { qos: 1 }, (err) => {
      if (err) this.log(`subscribe failed: ${err.message}`);
      else this.log(`subscribed ${this.topics.gateCommand}`);
    });

    this.client.on('message', (topic, payload) => {
      if (topic !== this.topics.gateCommand) return;
      try {
        const parsed = JSON.parse(payload.toString('utf8')) as GateCommandPayload;
        this.log(`<- gate/command ${JSON.stringify(parsed)}`);
        this.events.onCommand?.(parsed);
      } catch {
        this.log(`<- gate/command (invalid JSON): ${payload.toString('utf8')}`);
      }
    });

    this.publishSlots();
    this.publishHeartbeat();

    this.heartbeatTimer = setInterval(
      () => this.publishHeartbeat(),
      this.options.heartbeatIntervalMs ?? 10_000
    );

    const slotsInterval = this.options.slotsIntervalMs ?? 0;
    if (slotsInterval > 0) {
      this.slotsTimer = setInterval(() => this.publishSlots(), slotsInterval);
    }
    if (this.options.slotChangeIntervalMs && this.options.slotChangeIntervalMs > 0) {
      this.slotsTimer = setInterval(() => {
        this.toggleRandomSlot();
        this.publishSlots();
      }, this.options.slotChangeIntervalMs);
    }
  }

  private publish(topic: string, payload: unknown): void {
    if (!this.client) return;
    const body = JSON.stringify(payload);
    this.client.publish(topic, body, { qos: 1 }, (err) => {
      if (err) this.log(`publish ${topic} failed: ${err.message}`);
    });
    this.log(`-> ${topic} ${body}`);
  }

  buildSlotsPayload(): SlotsStatePayload {
    const slots = this.occupied.map((occupied, i) => ({
      slot: i + 1,
      occupied,
      locked: false,
    }));
    const freeCount = slots.filter((s) => !s.occupied).length;
    return {
      ts: Math.floor(Date.now() / 1000),
      free_count: freeCount,
      full: freeCount === 0,
      slots,
    };
  }

  buildHeartbeatPayload(): DeviceHeartbeatPayload {
    const uptime = Math.floor((Date.now() - this.timerStartedAt) / 1000);
    return {
      ts: Math.floor(Date.now() / 1000),
      gateway_rssi: -45 - Math.floor(this.random() * 30),
      nodes: {
        'esp32-s3': { online: true, uptime_sec: uptime, last_error: null },
        stm32h7: { online: true, uptime_sec: uptime, last_error: null },
        'esp32-cam': { online: true, uptime_sec: uptime, last_error: null },
        'esp32-p4': { online: true, uptime_sec: uptime, last_error: null },
      },
    };
  }

  publishSlots(): void {
    const payload = this.buildSlotsPayload();
    this.publish(this.topics.slots, payload);
    this.events.onSlots?.(payload);
  }

  publishHeartbeat(): void {
    const payload = this.buildHeartbeatPayload();
    this.publish(this.topics.heartbeat, payload);
    this.events.onHeartbeat?.(payload);
  }

  toggleRandomSlot(): void {
    const index = Math.floor(this.random() * this.occupied.length);
    this.occupied[index] = !this.occupied[index]!;
  }

  setSlot(slotNumber: number, occupied: boolean): void {
    if (slotNumber < 1 || slotNumber > 10) {
      throw new RangeError(`slot phai tu 1 den 10, nhan ${slotNumber}`);
    }
    this.occupied[slotNumber - 1] = occupied;
  }

  publishGateEvent(options: {
    direction: 'IN' | 'OUT';
    rfidUid?: string;
    plate?: string | null;
    actionTaken: GateEventPayload['action_taken'];
    sessionId?: string | null;
    imageUrl?: string | null;
  }): GateEventPayload {
    const payload: GateEventPayload = {
      ts: Math.floor(Date.now() / 1000),
      direction: options.direction,
      rfid_uid: options.rfidUid ?? RFID_POOL[Math.floor(this.random() * RFID_POOL.length)]!,
      plate:
        options.plate !== undefined
          ? options.plate
          : PLATE_POOL[Math.floor(this.random() * PLATE_POOL.length)]!,
      plate_confidence: options.plate ? 0.85 + this.random() * 0.14 : null,
      action_taken: options.actionTaken,
      image_url: options.imageUrl ?? null,
      session_id: options.sessionId ?? null,
    };
    this.publish(this.topics.gateEvent, payload);
    this.events.onGateEvent?.(payload);
    return payload;
  }

  async stop(): Promise<void> {
    if (this.heartbeatTimer) clearInterval(this.heartbeatTimer);
    if (this.slotsTimer) clearInterval(this.slotsTimer);
    this.heartbeatTimer = null;
    this.slotsTimer = null;

    if (this.client) {
      await new Promise<void>((resolve) => {
        this.client!.end(false, {}, () => resolve());
      });
      this.client = null;
    }
  }
}

/** Doc cau hinh simulator tu bien moi truong. */
export function simulatorOptionsFromEnv(env: NodeJS.ProcessEnv = process.env): SimulatorOptions {
  return {
    host: env.MQTT_HOST ?? '127.0.0.1',
    port: Number(env.MQTT_PORT ?? 1883),
    username: env.MQTT_USER || undefined,
    password: env.MQTT_PASS || undefined,
    topicPrefix: env.MQTT_TOPIC_PREFIX ?? 'spot-telemetry',
    heartbeatIntervalMs: Number(env.SIM_HEARTBEAT_MS ?? 10_000),
    slotsIntervalMs: Number(env.SIM_SLOTS_MS ?? 0),
    slotChangeIntervalMs: Number(env.SIM_SLOT_CHANGE_MS ?? 0),
    clientId: env.SIM_CLIENT_ID,
    seed: env.SIM_SEED ? Number(env.SIM_SEED) : undefined,
  };
}
