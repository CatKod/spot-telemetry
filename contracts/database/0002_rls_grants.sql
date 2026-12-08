-- =============================================================================
-- 0002_rls_grants.sql — Row Level Security + Grants + Storage + Realtime
-- IDEMPOTENT: chay lai nhieu lan khong loi.
--
-- Mo hinh truy cap:
--   anon         : web-user (cong khai, KHONG can dang nhap) - CHI DOC
--   authenticated: mobile app + web-admin - DOC + GHI (theo bang)
--   service_role : mqtt-bridge (server-side, key dich vu) - FULL
--
-- Luu y: `service_role` co BYPASSRLS nen KHONG can policy cho no. Nhung no
-- VAN can GRANT (RLS bo qua quyen, khong bo qua GRANT).
-- =============================================================================

-- -----------------------------------------------------------------------------
-- 1. BAT RLS TREN MOI BANG
-- -----------------------------------------------------------------------------
alter table public.parking_slots     enable row level security;
alter table public.rfid_cards        enable row level security;
alter table public.parking_sessions  enable row level security;
alter table public.gate_events       enable row level security;
alter table public.device_status     enable row level security;

-- -----------------------------------------------------------------------------
-- 2. XOA POLICY CU (Postgres khong co CREATE POLICY IF NOT EXISTS)
-- -----------------------------------------------------------------------------
drop policy if exists p_parking_slots_select_public      on public.parking_slots;
drop policy if exists p_parking_slots_update_authenticated on public.parking_slots;
drop policy if exists p_device_status_select_public      on public.device_status;
drop policy if exists p_device_status_update_authenticated on public.device_status;
drop policy if exists p_rfid_cards_select_authenticated   on public.rfid_cards;
drop policy if exists p_rfid_cards_insert_authenticated  on public.rfid_cards;
drop policy if exists p_rfid_cards_update_authenticated  on public.rfid_cards;
drop policy if exists p_parking_sessions_select_anon_active on public.parking_sessions;
drop policy if exists p_parking_sessions_select_authenticated on public.parking_sessions;
drop policy if exists p_parking_sessions_insert_authenticated on public.parking_sessions;
drop policy if exists p_parking_sessions_update_authenticated on public.parking_sessions;
drop policy if exists p_gate_events_select_public        on public.gate_events;
drop policy if exists p_gate_events_insert_authenticated on public.gate_events;

-- -----------------------------------------------------------------------------
-- 3. POLICY DOC
-- -----------------------------------------------------------------------------
-- parking_slots: doc cong khai, ghi chi cho authenticated
create policy p_parking_slots_select_public
  on public.parking_slots for select
  to anon, authenticated
  using (true);

create policy p_parking_slots_update_authenticated
  on public.parking_slots for update
  to authenticated
  using (true)
  with check (true);

-- device_status: doc cong khai, ghi chi cho authenticated
create policy p_device_status_select_public
  on public.device_status for select
  to anon, authenticated
  using (true);

create policy p_device_status_update_authenticated
  on public.device_status for update
  to authenticated
  using (true)
  with check (true);

-- rfid_cards: KHONG cho anon doc (danh sach the la du lieu quan tri).
-- web-user tra cuu phien dang gui bang bien so / 4 so cuoi the RFID,
-- thong qua bang parking_sessions, khong can doc rfid_cards.
create policy p_rfid_cards_select_authenticated
  on public.rfid_cards for select
  to authenticated
  using (true);

create policy p_rfid_cards_insert_authenticated
  on public.rfid_cards for insert
  to authenticated
  with check (true);

create policy p_rfid_cards_update_authenticated
  on public.rfid_cards for update
  to authenticated
  using (true)
  with check (true);

-- parking_sessions:
--   anon        -> chi thay phien DANG GUI (status = 'ACTIVE')
--   authenticated -> thay tat ca (admin xem lich su)
create policy p_parking_sessions_select_anon_active
  on public.parking_sessions for select
  to anon
  using (status = 'ACTIVE');

create policy p_parking_sessions_select_authenticated
  on public.parking_sessions for select
  to authenticated
  using (true);

create policy p_parking_sessions_insert_authenticated
  on public.parking_sessions for insert
  to authenticated
  with check (true);

create policy p_parking_sessions_update_authenticated
  on public.parking_sessions for update
  to authenticated
  using (true)
  with check (true);

-- gate_events: doc cong khai (web-user xem nhat ky cong), ghi chi cho authenticated
create policy p_gate_events_select_public
  on public.gate_events for select
  to anon, authenticated
  using (true);

create policy p_gate_events_insert_authenticated
  on public.gate_events for insert
  to authenticated
  with check (true);
-- -----------------------------------------------------------------------------
-- 5. GRANTS
-- -----------------------------------------------------------------------------
-- RLS khong phai lop bao ve duy nhat. Postgres kiem tra QUYEN (GRANT) truoc,
-- sau do moi kiem tra RLS. Supabase dang chuyen default privilege sang opt-in,
-- nen migration phai grant ro rang.
grant usage on schema public to anon, authenticated, service_role;

-- Go bat ky grant mac dinh con sot lai (du project cu hay project moi)
revoke all on table
  public.parking_slots,
  public.rfid_cards,
  public.parking_sessions,
  public.gate_events,
  public.device_status
from anon, authenticated;

-- anon: CHI DOC, va khong duoc doc rfid_cards
grant select on table
  public.parking_slots,
  public.parking_sessions,
  public.gate_events,
  public.device_status
to anon;

-- authenticated: doc tat ca; ghi theo pham vi
grant select, update on table
  public.parking_slots,
  public.device_status
to authenticated;

grant select, insert, update on table
  public.rfid_cards,
  public.parking_sessions,
  public.gate_events
to authenticated;

-- service_role: full read/write (co BYPASSRLS nen khong can policy)
grant select, insert, update, delete on table
  public.parking_slots,
  public.rfid_cards,
  public.parking_sessions,
  public.gate_events,
  public.device_status
to service_role;

-- gate_events.id la bigserial -> can quyen sequence de INSERT
grant usage, select on all sequences in schema public to authenticated, service_role;

-- -----------------------------------------------------------------------------
-- 6. STORAGE: bucket anh bien so
-- -----------------------------------------------------------------------------
-- Luu anh chup tu ESP32-CAM trong bucket 'plate-images'.
-- service_role (mqtt-bridge) upload; doc cong khai qua URL public.
--
-- KHONG chay `alter table storage.objects enable row level security` o day:
-- RLS da bat san, va lenh ALTER se fail voi 42501 (khong phai owner).
insert into storage.buckets (id, name, public)
values ('plate-images', 'plate-images', true)
on conflict (id) do update
  set public = excluded.public;

-- Public read: bucket da public=true nen URL public doc duoc, KHONG can
-- policy SELECT rong -> tranh canh bao 0025_public_bucket_allows_listing
-- (cho phep client liet ke toan bo file trong bucket).

drop policy if exists p_storage_plate_images_insert on storage.objects;
drop policy if exists p_storage_plate_images_update on storage.objects;
drop policy if exists p_storage_plate_images_delete on storage.objects;

-- Upload / ghi de / xoa: authenticated + service_role
create policy p_storage_plate_images_insert
  on storage.objects for insert
  to authenticated, service_role
  with check (bucket_id = 'plate-images');

create policy p_storage_plate_images_update
  on storage.objects for update
  to authenticated, service_role
  using (bucket_id = 'plate-images')
  with check (bucket_id = 'plate-images');

create policy p_storage_plate_images_delete
  on storage.objects for delete
  to authenticated, service_role
  using (bucket_id = 'plate-images');

-- -----------------------------------------------------------------------------
-- 7. REALTIME PUBLICATION (idempotent)
-- -----------------------------------------------------------------------------
-- Publication mac dinh cua Supabase la 'supabase_realtime' va KHONG tu chua
-- tat ca bang -> can them tung bang. Neu publication da duoc dat 'FOR ALL
-- TABLES' thi lenh ADD TABLE se loi, nen can kiem tra truoc.
do $$
declare
  v_all_tables boolean;
  v_table text;
  v_tables text[] := array[
    'parking_slots',
    'parking_sessions',
    'gate_events',
    'device_status'
  ];
begin
  select p.puballtables
    into v_all_tables
    from pg_catalog.pg_publication p
   where p.pubname = 'supabase_realtime';

  if not found then
    create publication supabase_realtime;
    v_all_tables := false;
  end if;

  if not v_all_tables then
    foreach v_table in array v_tables loop
      if not exists (
        select 1
          from pg_catalog.pg_publication_tables
         where pubname = 'supabase_realtime'
           and schemaname = 'public'
           and tablename = v_table
      ) then
        execute format(
          'alter publication supabase_realtime add table %I.%I',
          'public',
          v_table
        );
      end if;
    end loop;
  end if;
end
$$;
