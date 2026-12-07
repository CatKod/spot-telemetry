// Shared Supabase client factory & table constants
// Implement createClient wrapper once @supabase/supabase-js is installed in workspace.

export const TABLES = {
  PARKING_SLOTS: 'parking_slots',
  RFID_CARDS: 'rfid_cards',
  PARKING_SESSIONS: 'parking_sessions',
  GATE_EVENTS: 'gate_events',
  DEVICE_STATUS: 'device_status',
} as const;
