/**
 * Generated TypeScript types cho Supabase database `spot-telemetry`.
 *
 * Nguon su: `contracts/database/0001_schema.sql` + `0002_rls_grants.sql`
 * Shape giong het output cua `supabase gen types typescript`:
 *   npx supabase gen types typescript --local --schema public > contracts/database/types.ts
 *
 * Khi schema doi, SINH LAI file nay thay vi sua tay.
 */

export type Json =
  | string
  | number
  | boolean
  | null
  | { [key: string]: Json | undefined }
  | Json[];

export type Database = {
  __InternalSupabase: {
    PostgrestVersion: '12';
  };
  public: {
    Tables: {
      parking_slots: {
        Row: {
          is_locked: boolean;
          row_group: number;
          slot_number: number;
          status: Database['public']['Enums']['slot_status'];
          updated_at: string;
        };
        Insert: {
          is_locked?: boolean;
          row_group: number;
          slot_number: number;
          status?: Database['public']['Enums']['slot_status'];
          updated_at?: string;
        };
        Update: {
          is_locked?: boolean;
          row_group?: number;
          slot_number?: number;
          status?: Database['public']['Enums']['slot_status'];
          updated_at?: string;
        };
        Relationships: [];
      };
      rfid_cards: {
        Row: {
          created_at: string;
          default_plate: string | null;
          is_active: boolean;
          is_master: boolean;
          label: string | null;
          uid: string;
        };
        Insert: {
          created_at?: string;
          default_plate?: string | null;
          is_active?: boolean;
          is_master?: boolean;
          label?: string | null;
          uid: string;
        };
        Update: {
          created_at?: string;
          default_plate?: string | null;
          is_active?: boolean;
          is_master?: boolean;
          label?: string | null;
          uid?: string;
        };
        Relationships: [];
      };
      parking_sessions: {
        Row: {
          admin_note: string | null;
          fee_amount: number;
          id: string;
          plate_image_in_url: string | null;
          plate_image_out_url: string | null;
          plate_in: string | null;
          plate_out: string | null;
          plate_verified: boolean;
          rfid_uid: string;
          status: Database['public']['Enums']['session_status'];
          time_in: string;
          time_out: string | null;
        };
        Insert: {
          admin_note?: string | null;
          fee_amount?: number;
          id?: string;
          plate_image_in_url?: string | null;
          plate_image_out_url?: string | null;
          plate_in?: string | null;
          plate_out?: string | null;
          plate_verified?: boolean;
          rfid_uid: string;
          status?: Database['public']['Enums']['session_status'];
          time_in?: string;
          time_out?: string | null;
        };
        Update: {
          admin_note?: string | null;
          fee_amount?: number;
          id?: string;
          plate_image_in_url?: string | null;
          plate_image_out_url?: string | null;
          plate_in?: string | null;
          plate_out?: string | null;
          plate_verified?: boolean;
          rfid_uid?: string;
          status?: Database['public']['Enums']['session_status'];
          time_in?: string;
          time_out?: string | null;
        };
        Relationships: [
          {
            foreignKeyName: 'parking_sessions_rfid_uid_fkey';
            columns: ['rfid_uid'];
            isOneToOne: false;
            referencedRelation: 'rfid_cards';
            referencedColumns: ['uid'];
          },
        ];
      };
      gate_events: {
        Row: {
          action_taken: Database['public']['Enums']['gate_action_taken'];
          created_at: string;
          detected_plate: string | null;
          direction: Database['public']['Enums']['gate_direction'];
          id: number;
          image_url: string | null;
          matched_session_id: string | null;
          rfid_uid: string | null;
        };
        Insert: {
          action_taken: Database['public']['Enums']['gate_action_taken'];
          created_at?: string;
          detected_plate?: string | null;
          direction: Database['public']['Enums']['gate_direction'];
          id?: never;
          image_url?: string | null;
          matched_session_id?: string | null;
          rfid_uid?: string | null;
        };
        Update: {
          action_taken?: Database['public']['Enums']['gate_action_taken'];
          created_at?: string;
          detected_plate?: string | null;
          direction?: Database['public']['Enums']['gate_direction'];
          id?: never;
          image_url?: string | null;
          matched_session_id?: string | null;
          rfid_uid?: string | null;
        };
        Relationships: [
          {
            foreignKeyName: 'gate_events_matched_session_id_fkey';
            columns: ['matched_session_id'];
            isOneToOne: false;
            referencedRelation: 'parking_sessions';
            referencedColumns: ['id'];
          },
        ];
      };
      device_status: {
        Row: {
          device_id: Database['public']['Enums']['device_node_id'];
          is_online: boolean;
          last_error: string | null;
          last_seen: string;
          rssi: number | null;
          uptime_sec: number;
        };
        Insert: {
          device_id: Database['public']['Enums']['device_node_id'];
          is_online?: boolean;
          last_error?: string | null;
          last_seen?: string;
          rssi?: number | null;
          uptime_sec?: number;
        };
        Update: {
          device_id?: Database['public']['Enums']['device_node_id'];
          is_online?: boolean;
          last_error?: string | null;
          last_seen?: string;
          rssi?: number | null;
          uptime_sec?: number;
        };
        Relationships: [];
      };
    };
    Views: {
      [_ in never]: never;
    };
    Functions: {
      [_ in never]: never;
    };
    Enums: {
      device_node_id: 'esp32-s3' | 'stm32h7' | 'esp32-cam' | 'esp32-p4';
      gate_action_taken:
        | 'OPENED_AUTO'
        | 'OPENED_ADMIN'
        | 'DENIED_FULL'
        | 'DENIED_MISMATCH';
      gate_direction: 'IN' | 'OUT';
      session_status: 'ACTIVE' | 'COMPLETED' | 'ALERT_MISMATCH' | 'CANCELLED';
      slot_status: 'FREE' | 'OCCUPIED' | 'MAINTENANCE';
    };
    CompositeTypes: {
      [_ in never]: never;
    };
  };
};

type DatabaseWithoutInternals = Omit<Database, '__InternalSupabase'>;
type DefaultSchema = DatabaseWithoutInternals[Extract<keyof DatabaseWithoutInternals, 'public'>];

export type Tables<T extends keyof DefaultSchema['Tables']> =
  DefaultSchema['Tables'][T]['Row'];
export type TablesInsert<T extends keyof DefaultSchema['Tables']> =
  DefaultSchema['Tables'][T]['Insert'];
export type TablesUpdate<T extends keyof DefaultSchema['Tables']> =
  DefaultSchema['Tables'][T]['Update'];
export type Enums<T extends keyof DefaultSchema['Enums']> = DefaultSchema['Enums'][T];

export type ParkingSlot = Tables<'parking_slots'>;
export type RfidCard = Tables<'rfid_cards'>;
export type ParkingSession = Tables<'parking_sessions'>;
export type GateEvent = Tables<'gate_events'>;
export type DeviceStatus = Tables<'device_status'>;

export type SlotStatus = Enums<'slot_status'>;
export type SessionStatus = Enums<'session_status'>;
export type GateDirection = Enums<'gate_direction'>;
export type DeviceNodeId = Enums<'device_node_id'>;
export type GateActionTaken = Enums<'gate_action_taken'>;
