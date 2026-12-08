/**
 * MqttBridge — dong bo du lieu giua MQTT broker va Supabase.
 *
 * Chay nhu mot service long-lived (Node). Noi MQTT vao 4 topic cua
 * `contracts/mqtt-topics/`, ghi xuong Supabase theo schema trong
 * `contracts/database/`.
 *
 *   MQTT {prefix}/slots/state        -> upsert parking_slots
 *   MQTT {prefix}/gate/event         -> insert gate_events + quan ly parking_sessions
 *   MQTT {prefix}/devices/heartbeat  -> upsert device_status
 *
 * Chiem ro co the dung khi thieu phan cung: simulator + broker local la du.
 */

import mqtt from 'mqtt';
import type {
  DeviceHeartbeatPayload,
  GateCommandPayload,
  GateEventPayload,
  SlotsStatePayload,
} from '@spot-telemetry/shared-types';
import { matchPlate, normalizePlate } from '@spot-telemetry/parking-utils';
import {
  createServerClient,
  TABLES,
  type SpotTelemetryClient,
} from '@spot-telemetry/supabase-client';
import type { Database } from '../../../contracts/database/types.ts';

export interface BridgeOptions {
  mqttUrl: string;
  mqttUsername?: string;
  mqttPassword?: string;
  topicPrefix: string;
  client?: SpotTelemetryClient;
  /** So sanh bien so sai nhieu ky tu duoc chap nhan (mo = 1). */
  plateFuzzyThreshold?: number;
  /** Ngan chan tao session moi neu da co 1 session ACTIVE cho cung the. */
  log?: (message: string) => void;
}

export interface BridgeEvents {
  onSlotsApplied?: (payload: SlotsStatePayload) => void;
  onGateEventApplied?: (result: GateEventResult) => void;
  onHeartbeatApplied?: (payload: DeviceHeartbeatPayload) => void;
  onError?: (error: Error) => void;
}

/** Ket qua xu ly mot su kien cong. */
export interface GateEventResult {
  event: GateEventPayload;
  /** `true` neu da tao/cap nhat phien gui xe. */
  sessionTouched: boolean;
  /** `true` neu phai mo gate (the RFID hoac admin override). */
  shouldOpen: boolean;
  /** Ly do trich xuat. */
  reason: 'RFID_MATCH' | 'PLATE_MATCH' | 'FUZZY_PLATE_MATCH' | 'MASTER_CARD' | 'NO_MATCH' | 'FULL';
  /** Phien gui xe lien quan (neu co). */
  sessionId?: string;
  /** `true` neu co bien so mo (confidence < 0.6) — can admin xac nhan. */
  needsReview: boolean;
}

export class MqttBridge {
  private client: mqtt.MqttClient | null = null;
  private supabase: SpotTelemetryClient;
  private readonly log: (message: string) => void;
  private readonly fuzzyThreshold: number;
  private readonly options: BridgeOptions;
  private readonly events: BridgeEvents;

  constructor(options: BridgeOptions, events: BridgeEvents = {}) {
    this.options = options;
    this.events = events;
    this.supabase = options.client ?? createServerClient();
    this.log = options.log ?? (() => {});
    this.fuzzyThreshold = options.plateFuzzyThreshold ?? 1;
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
    this.client = mqtt.connect(this.options.mqttUrl, {
      username: this.options.mqttUsername,
      password: this.options.mqttPassword,
      clientId: `mqtt-bridge-${Math.floor(Date.now() % 100000)}`,
      reconnectPeriod: 3000,
      clean: true,
    });

    await new Promise<void>((resolve, reject) => {
      const timer = setTimeout(() => reject(new Error('MQTT connect timeout')), 15000);
      this.client!.once('connect', () => {
        clearTimeout(timer);
        resolve();
      });
      this.client!.once('error', (err) => {
        clearTimeout(timer);
        reject(err);
      });
    });

    this.log(`connected to ${this.options.mqttUrl}`);

    await new Promise<void>((resolve, reject) => {
      this.client!.subscribe(
        [this.topics.slots, this.topics.gateEvent, this.topics.heartbeat],
        { qos: 1 },
        (err) => (err ? reject(err) : resolve())
      );
    });
    this.log(`subscribed: ${this.topics.slots}, ${this.topics.gateEvent}, ${this.topics.heartbeat}`);

    this.client.on('message', (topic, payload) => {
      void this.handleMessage(topic, payload.toString('utf8'));
    });
  }

  private async handleMessage(topic: string, raw: string): Promise<void> {
    try {
      if (topic === this.topics.slots) {
        const payload = JSON.parse(raw) as SlotsStatePayload;
        await this.applySlots(payload);
      } else if (topic === this.topics.gateEvent) {
        const payload = JSON.parse(raw) as GateEventPayload;
        const result = await this.applyGateEvent(payload);
        this.events.onGateEventApplied?.(result);
      } else if (topic === this.topics.heartbeat) {
        const payload = JSON.parse(raw) as DeviceHeartbeatPayload;
        await this.applyHeartbeat(payload);
      }
    } catch (err) {
      const error = err instanceof Error ? err : new Error(String(err));
      this.log(`loi xu ly ${topic}: ${error.message}`);
      this.events.onError?.(error);
    }
  }

  // -------------------------------------------------------------------------
  // slots/state -> parking_slots
  // -------------------------------------------------------------------------

  async applySlots(payload: SlotsStatePayload): Promise<void> {
    const rows = payload.slots.map((slot) => ({
      slot_number: slot.slot,
      // `row_group` la bat buoc NOT NULL trong DB: o 1-5 thuoc day 1, o 6-10 thuoc day 2.
      row_group: slot.slot <= 5 ? 1 : 2,
      status: slot.occupied ? ('OCCUPIED' as const) : ('FREE' as const),
      is_locked: slot.locked ?? false,
    }));

    const { error } = await this.supabase
      .from(TABLES.PARKING_SLOTS)
      .upsert(rows, { onConflict: 'slot_number' });
    if (error) throw new Error(`upsert parking_slots: ${error.message}`);

    this.log(`cap nhat ${rows.length} o do`);
    this.events.onSlotsApplied?.(payload);
  }

  // -------------------------------------------------------------------------
  // gate/event -> gate_events + parking_sessions
  // -------------------------------------------------------------------------

  async applyGateEvent(payload: GateEventPayload): Promise<GateEventResult> {
    const direction = payload.direction;
    const uid = payload.rfid_uid?.trim() ?? '';
    const plate = payload.plate ? normalizePlate(payload.plate) : null;

    const result = await this.resolveGateDecision(payload, uid, plate);

    // Firmware da tu quyet dinh mo/deny. Bridge co the phai override (vi du:
    // the Master ma firmware chua nhan ra) -> gui lenh OVERRIDE_ALLOW.
    if (result.shouldOpen && !payload.action_taken.startsWith('OPENED')) {
      this.publishCommand({
        command_id: `ovr-${Date.now()}`,
        action: 'OVERRIDE_ALLOW',
        session_id: result.sessionId ?? null,
        issued_by: 'mqtt-bridge',
        ts: Math.floor(Date.now() / 1000),
      });
    }

    // Ghi nhat ky su kien. `matched_session_id` tro ve session neu co.
    const { data: inserted, error } = await this.supabase
      .from(TABLES.GATE_EVENTS)
      .insert({
        direction,
        rfid_uid: uid || null,
        detected_plate: plate,
        matched_session_id: result.sessionId ?? null,
        action_taken: payload.action_taken,
        image_url: payload.image_url ?? null,
      })
      .select('id')
      .maybeSingle();
    if (error) throw new Error(`insert gate_events: ${error.message}`);

    // Ghi nhat ky va ban ghi session co the khac id voi payload (fallback).
    if (result.sessionTouched && result.sessionId && result.sessionId !== payload.session_id) {
      // Session da duoc xu ly o resolveGateDecision; chi can dong bo payload.
    }

    this.log(
      `gate/event ${direction} uid=${uid || '(rong)'} plate=${plate ?? '(null)'} -> ${result.reason}${
        inserted?.id ? ` (event #${inserted.id})` : ''
      }`
    );

    return { ...result, event: payload };
  }

  /**
   * Quyet dinh mo/deny cong + tim phien gui xe lien quan.
   *
   * Thu tu uu tien (theo PROJECT_IDEA):
   *   1. The RFID co `is_master` -> MASTER_CARD, luon mo.
   *   2. Chuyen IN: tao session ACTIVE neu chua co session ACTIVE cho the do.
   *   3. Chuyen OUT: dong session ACTIVE cua the do.
   *   4. Khi co bien so, doi chieu voi `plate_in` cua session (fuzzy) de tang
   *      `plate_verified`.
   *   5. Neu khong khop -> DENIED_MISMATCH, danh dau session ALERT_MISMATCH.
   */
  private async resolveGateDecision(
    payload: GateEventPayload,
    uid: string,
    plate: string | null
  ): Promise<Omit<GateEventResult, 'event'>> {
    const empty: Omit<GateEventResult, 'event'> = {
      sessionTouched: false,
      shouldOpen: false,
      reason: 'NO_MATCH',
      needsReview: false,
    };

    if (uid) {
      const { data: card } = await this.supabase
        .from(TABLES.RFID_CARDS)
        .select('uid, is_master, is_active, default_plate')
        .eq('uid', uid)
        .maybeSingle();

      if (card?.is_master) {
        return {
          sessionTouched: false,
          shouldOpen: true,
          reason: 'MASTER_CARD',
          needsReview: false,
        };
      }
      if (card && card.is_active === false) {
        return { ...empty, reason: 'NO_MATCH', needsReview: true };
      }
    }

    if (payload.direction === 'IN') {
      // Khong doc duoc the -> khong tao session (FK `rfid_uid` bat buoc tro ve
      // `rfid_cards`). Admin phim thu cong.
      if (!uid) {
        return { ...empty, needsReview: true };
      }

      // Khong the tao 2 session ACTIVE cho cung mot the (unique index DB).
      const { data: existing } = await this.supabase
        .from(TABLES.PARKING_SESSIONS)
        .select('id, plate_in, plate_verified')
        .eq('rfid_uid', uid)
        .eq('status', 'ACTIVE')
        .maybeSingle();

      if (existing) {
        // The da gui xe: khong tao session moi, co the xac nhan bien so.
        const verified = await this.verifyPlate(existing.id, plate, existing.plate_in);
        return {
          sessionTouched: true,
          shouldOpen: false,
          reason: 'RFID_MATCH',
          sessionId: existing.id,
          needsReview: plate !== null && !verified,
        };
      }

      const { data: created, error } = await this.supabase
        .from(TABLES.PARKING_SESSIONS)
        .insert({
          rfid_uid: uid,
          plate_in: plate,
          plate_verified: false,
          status: 'ACTIVE',
          plate_image_in_url: payload.image_url ?? null,
        })
        .select('id')
        .maybeSingle();
      if (error) throw new Error(`insert parking_sessions: ${error.message}`);

      // Kiem tra day du (chi 10 o) -> DENIED_FULL.
      const { data: slots } = await this.supabase
        .from(TABLES.PARKING_SLOTS)
        .select('status')
        .eq('status', 'FREE');
      const freeCount = slots?.length ?? 0;
      if (freeCount === 0) {
        await this.supabase
          .from(TABLES.PARKING_SESSIONS)
          .update({ status: 'CANCELLED' })
          .eq('id', created!.id);
        return {
          sessionTouched: true,
          shouldOpen: false,
          reason: 'FULL',
          sessionId: created!.id,
          needsReview: false,
        };
      }

      const verified = await this.verifyPlate(created!.id, plate, plate);
      return {
        sessionTouched: true,
        shouldOpen: true,
        reason: 'RFID_MATCH',
        sessionId: created!.id,
        needsReview: plate !== null && !verified,
      };
    }

    // direction === 'OUT'
    if (!uid) {
      return { ...empty, needsReview: true };
    }

    const { data: active } = await this.supabase
      .from(TABLES.PARKING_SESSIONS)
      .select('id, plate_in, plate_verified')
      .eq('rfid_uid', uid)
      .eq('status', 'ACTIVE')
      .maybeSingle();

    if (!active) {
      // Khong co session dang gui -> khong mo cong, can admin xu ly.
      return { ...empty, needsReview: true };
    }

    const verified = await this.verifyPlate(active.id, plate, active.plate_in);
    const mismatch = plate !== null && active.plate_in !== null && !verified;

    const { data: closed, error } = await this.supabase
      .from(TABLES.PARKING_SESSIONS)
      .update({
        plate_out: plate,
        status: mismatch ? 'ALERT_MISMATCH' : 'COMPLETED',
        time_out: new Date().toISOString(),
        plate_image_out_url: payload.image_url ?? null,
      })
      .eq('id', active.id)
      .select('id')
      .maybeSingle();
    if (error) throw new Error(`update parking_sessions: ${error.message}`);

    if (mismatch) {
      return {
        sessionTouched: true,
        shouldOpen: false,
        reason: 'NO_MATCH',
        sessionId: active.id,
        needsReview: true,
      };
    }

    return {
      sessionTouched: true,
      shouldOpen: true,
      reason: plate ? 'PLATE_MATCH' : 'RFID_MATCH',
      sessionId: active.id,
      needsReview: false,
    };
  }

  /**
   * So sanh bien so giua cong va session. Chap nhan sai 1 ky tu (OCR mo).
   * Tra `true` neu khop.
   */
  private async verifyPlate(
    sessionId: string,
    incoming: string | null,
    stored: string | null
  ): Promise<boolean> {
    if (!incoming || !stored) {
      // Khong co bien so de doi -> khong xac nhan duoc, nhung khong co lech.
      return incoming === null && stored === null;
    }

    const match = matchPlate(stored, incoming);
    const matched =
      match.kind === 'EXACT' ||
      (match.kind === 'FUZZY' && (match.distance ?? 99) <= this.fuzzyThreshold);

    if (matched) {
      await this.supabase
        .from(TABLES.PARKING_SESSIONS)
        .update({ plate_verified: true })
        .eq('id', sessionId);
    }
    return matched;
  }

  // -------------------------------------------------------------------------
  // devices/heartbeat -> device_status
  // -------------------------------------------------------------------------

  async applyHeartbeat(payload: DeviceHeartbeatPayload): Promise<void> {
    const now = new Date().toISOString();
    const rows = Object.entries(payload.nodes).map(([deviceId, node]) => ({
      device_id: deviceId as Database['public']['Enums']['device_node_id'],
      is_online: node.online,
      rssi: payload.gateway_rssi,
      uptime_sec: node.uptime_sec ?? 0,
      last_error: node.last_error ?? null,
      last_seen: now,
    }));

    const { error } = await this.supabase
      .from(TABLES.DEVICE_STATUS)
      .upsert(rows, { onConflict: 'device_id' });
    if (error) throw new Error(`upsert device_status: ${error.message}`);

    this.log(`cap nhat heartbeat cho ${rows.length} thiet bi`);
    this.events.onHeartbeatApplied?.(payload);
  }

  // -------------------------------------------------------------------------
  // gate/command (xuong)
  // -------------------------------------------------------------------------

  /** Gui lenh mo/dong servo xuong firmware qua MQTT. */
  publishCommand(command: GateCommandPayload): void {
    if (!this.client) throw new Error('bridge chua ket noi MQTT');
    const body = JSON.stringify(command);
    this.client.publish(this.topics.gateCommand, body, { qos: 1 }, (err) => {
      if (err) this.log(`publish gate/command that bai: ${err.message}`);
      else this.log(`-> gate/command ${body}`);
    });
  }

  async stop(): Promise<void> {
    if (this.client) {
      await new Promise<void>((resolve) => {
        this.client!.end(false, {}, () => resolve());
      });
      this.client = null;
    }
  }
}
