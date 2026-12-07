-- Supabase PostgreSQL Schema for spot-telemetry (10-slot Smart Parking Model)

create type slot_status as enum ('FREE', 'OCCUPIED', 'MAINTENANCE');
create type session_status as enum ('ACTIVE', 'COMPLETED', 'ALERT_MISMATCH', 'CANCELLED');
create type gate_direction as enum ('IN', 'OUT');
create type device_node_id as enum ('esp32-s3', 'stm32h7', 'esp32-cam', 'esp32-p4');

-- 1. Trạng thái 10 ô đỗ xe
create table if not exists public.parking_slots (
  slot_number smallint primary key check (slot_number between 1 and 10),
  row_group smallint not null check (row_group in (1, 2)), -- 1: dãy IR 1 (1-5), 2: dãy IR 2 (6-10)
  status slot_status not null default 'FREE',
  is_locked boolean not null default false, -- Admin khóa bảo trì
  updated_at timestamptz not null default now()
);

-- Seed sẵn 10 ô đỗ
insert into public.parking_slots (slot_number, row_group)
values
  (1, 1), (2, 1), (3, 1), (4, 1), (5, 1),
  (6, 2), (7, 2), (8, 2), (9, 2), (10, 2)
on conflict (slot_number) do nothing;

-- 2. Danh sách thẻ RFID
create table if not exists public.rfid_cards (
  uid text primary key,
  label text,
  default_plate text,
  is_master boolean not null default false,
  is_active boolean not null default true,
  created_at timestamptz not null default now()
);

-- 3. Phiên gửi xe (Check-in / Check-out)
create table if not exists public.parking_sessions (
  id uuid primary key default gen_random_uuid(),
  rfid_uid text not null references public.rfid_cards(uid),
  plate_in text,
  plate_out text,
  plate_verified boolean not null default false,
  plate_image_in_url text,
  plate_image_out_url text,
  status session_status not null default 'ACTIVE',
  time_in timestamptz not null default now(),
  time_out timestamptz,
  fee_amount integer default 0,
  admin_note text
);

create index if not exists idx_sessions_status on public.parking_sessions(status);
create index if not exists idx_sessions_rfid on public.parking_sessions(rfid_uid);

-- 4. Log sự kiện cổng (Siêu âm + CAM + RFID + Servo)
create table if not exists public.gate_events (
  id bigserial primary key,
  direction gate_direction not null,
  rfid_uid text,
  detected_plate text,
  matched_session_id uuid references public.parking_sessions(id),
  action_taken text not null, -- 'OPENED_AUTO', 'OPENED_ADMIN', 'DENIED_FULL', 'DENIED_MISMATCH'
  image_url text,
  created_at timestamptz not null default now()
);

-- 5. Trạng thái sức khỏe 4 MCU
create table if not exists public.device_status (
  device_id device_node_id primary key,
  is_online boolean not null default false,
  rssi integer,
  uptime_sec bigint default 0,
  last_error text,
  last_seen timestamptz not null default now()
);

insert into public.device_status (device_id)
values ('esp32-s3'), ('stm32h7'), ('esp32-cam'), ('esp32-p4')
on conflict (device_id) do nothing;

-- Bật Supabase Realtime cho các bảng cần cập nhật tức thì lên Web/Mobile
alter publication supabase_realtime add table public.parking_slots;
alter publication supabase_realtime add table public.parking_sessions;
alter publication supabase_realtime add table public.gate_events;
alter publication supabase_realtime add table public.device_status;
