-- =============================================================================
-- 0001_schema.sql — Enum, bảng, index, trigger cho spot-telemetry
-- Supabase PostgreSQL. IDEMPOTENT: chạy lại nhiều lần không lỗi.
--
-- Thứ tự áp dụng: 0001 -> 0002 -> 0003 (số thứ tự = thứ tự chạy)
-- =============================================================================

-- -----------------------------------------------------------------------------
-- 1. ENUM TYPES
-- -----------------------------------------------------------------------------
do $$
begin
  if not exists (select 1 from pg_type t
                 join pg_namespace n on n.oid = t.typnamespace
                 where n.nspname = 'public' and t.typname = 'slot_status') then
    create type public.slot_status as enum ('FREE', 'OCCUPIED', 'MAINTENANCE');
  end if;
  if not exists (select 1 from pg_type t
                 join pg_namespace n on n.oid = t.typnamespace
                 where n.nspname = 'public' and t.typname = 'session_status') then
    create type public.session_status as enum ('ACTIVE', 'COMPLETED', 'ALERT_MISMATCH', 'CANCELLED');
  end if;
  if not exists (select 1 from pg_type t
                 join pg_namespace n on n.oid = t.typnamespace
                 where n.nspname = 'public' and t.typname = 'gate_direction') then
    create type public.gate_direction as enum ('IN', 'OUT');
  end if;
  if not exists (select 1 from pg_type t
                 join pg_namespace n on n.oid = t.typnamespace
                 where n.nspname = 'public' and t.typname = 'gate_action_taken') then
    create type public.gate_action_taken as enum ('OPENED_AUTO', 'OPENED_ADMIN', 'DENIED_FULL', 'DENIED_MISMATCH');
  end if;
  if not exists (select 1 from pg_type t
                 join pg_namespace n on n.oid = t.typnamespace
                 where n.nspname = 'public' and t.typname = 'device_node_id') then
    create type public.device_node_id as enum ('esp32-s3', 'stm32h7', 'esp32-cam', 'esp32-p4');
  end if;
end
$$;
-- -----------------------------------------------------------------------------
-- 2. BANG TRANG THAI 10 O DO
-- -----------------------------------------------------------------------------
create table if not exists public.parking_slots (
  slot_number smallint primary key check (slot_number between 1 and 10),
  row_group smallint not null check (row_group in (1, 2)),
  status public.slot_status not null default 'FREE',
  is_locked boolean not null default false,
  updated_at timestamptz not null default now()
);

comment on table public.parking_slots is 'Trang thai 10 o do xe. row_group 1 = day IR 1 (o 1-5), 2 = day IR 2 (o 6-10).';

-- -----------------------------------------------------------------------------
-- 3. DANH SACH THE RFID
-- -----------------------------------------------------------------------------
create table if not exists public.rfid_cards (
  uid text primary key,
  label text,
  default_plate text,
  is_master boolean not null default false,
  is_active boolean not null default true,
  created_at timestamptz not null default now()
);

comment on table public.rfid_cards is 'The RFID. is_master = the Master dung mo khoa emergency khi lech bien so.';

-- -----------------------------------------------------------------------------
-- 4. PHIEN GUI XE (CHECK-IN / CHECK-OUT)
-- -----------------------------------------------------------------------------
create table if not exists public.parking_sessions (
  id uuid primary key default gen_random_uuid(),
  rfid_uid text not null references public.rfid_cards(uid) on update cascade on delete restrict,
  plate_in text,
  plate_out text,
  plate_verified boolean not null default false,
  plate_image_in_url text,
  plate_image_out_url text,
  status public.session_status not null default 'ACTIVE',
  time_in timestamptz not null default now(),
  time_out timestamptz,
  fee_amount integer not null default 0 check (fee_amount >= 0),
  admin_note text
);

comment on table public.parking_sessions is 'Moi phien gui xe. plate_verified=false nghia la bien so vao bi mo/OCR that bai.';

-- -----------------------------------------------------------------------------
-- 5. NHAT KY SU KIEN CONG (SIEU AM + CAM + RFID + SERVO)
-- -----------------------------------------------------------------------------
create table if not exists public.gate_events (
  id bigserial primary key,
  direction public.gate_direction not null,
  rfid_uid text,
  detected_plate text,
  matched_session_id uuid references public.parking_sessions(id) on delete set null,
  action_taken public.gate_action_taken not null,
  image_url text,
  created_at timestamptz not null default now()
);

comment on table public.gate_events is 'Nhat ky su kien ra/vao cong. action_taken la enum da khoa o contract.';

-- -----------------------------------------------------------------------------
-- 6. TRANG THAI SUC KHOE 4 MCU
-- -----------------------------------------------------------------------------
create table if not exists public.device_status (
  device_id public.device_node_id primary key,
  is_online boolean not null default false,
  rssi integer,
  uptime_sec bigint not null default 0,
  last_error text,
  last_seen timestamptz not null default now()
);

comment on table public.device_status is 'Trang thai Online/Offline cua 4 MCU, cap nhat qua MQTT heartbeat.';
-- -----------------------------------------------------------------------------
-- 7. INDEX
-- -----------------------------------------------------------------------------
create index if not exists idx_sessions_status on public.parking_sessions(status);
create index if not exists idx_sessions_rfid on public.parking_sessions(rfid_uid);
create index if not exists idx_sessions_time_in on public.parking_sessions(time_in desc);
create index if not exists idx_sessions_plate_in on public.parking_sessions(plate_in);
create index if not exists idx_sessions_plate_out on public.parking_sessions(plate_out);
create index if not exists idx_sessions_active_rfid on public.parking_sessions(rfid_uid) where status = 'ACTIVE';
create index if not exists idx_gate_events_created on public.gate_events(created_at desc);
create index if not exists idx_gate_events_direction on public.gate_events(direction);
create index if not exists idx_gate_events_matched on public.gate_events(matched_session_id);

-- Moi the RFID chi duoc co toi da 1 phien ACTIVE tai mot thoi diem.
-- Bat buoc cho nghiep vu: quet the khi da co phien ACTIVE phai bi tu choi.
create unique index if not exists uniq_active_session_per_rfid
  on public.parking_sessions(rfid_uid)
  where status = 'ACTIVE';

-- -----------------------------------------------------------------------------
-- 8. TRIGGER updated_at
-- -----------------------------------------------------------------------------
create or replace function public.set_updated_at()
returns trigger
language plpgsql
set search_path = ''
as $$
begin
  new.updated_at := pg_catalog.now();
  return new;
end;
$$;

drop trigger if exists trg_parking_slots_updated_at on public.parking_slots;
create trigger trg_parking_slots_updated_at
  before update on public.parking_slots
  for each row
  execute function public.set_updated_at();

-- -----------------------------------------------------------------------------
-- 9. SEED DU LIEU CO BAN
-- -----------------------------------------------------------------------------
insert into public.parking_slots (slot_number, row_group)
values
  (1, 1), (2, 1), (3, 1), (4, 1), (5, 1),
  (6, 2), (7, 2), (8, 2), (9, 2), (10, 2)
on conflict (slot_number) do nothing;

insert into public.device_status (device_id)
values ('esp32-s3'), ('stm32h7'), ('esp32-cam'), ('esp32-p4')
on conflict (device_id) do nothing;

-- The RFID mau cho moi truong demo. uid = hex string nhu RC522 that (4-16 ky tu hex).
insert into public.rfid_cards (uid, label, default_plate, is_master, is_active)
values
  ('A1B2C3D4', 'The mau 1 - Nguyen Van A', '51A12345', false, true),
  ('B2C3D4E5', 'The mau 2 - Tran Thi B', '51B98765', false, true),
  ('DEADBEEF', 'The Master (mo khoa emergency)', null, true, true)
on conflict (uid) do nothing;
