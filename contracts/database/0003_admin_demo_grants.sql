-- =============================================================================
-- 0003_admin_demo_grants.sql — Mo quyen demo cho Web Admin (khong co man login)
-- IDEMPOTENT: chay lai nhieu lan khong loi.
--
-- Ghi chu: Trong pham vi do an bao ve, `apps/web-admin` chay bang `anon` key
-- de giang vien / nguoi dung co the thao tac truc tiep (xem danh sach the RFID,
-- khoa/mo bao tri o do, sua bien so mo) ma khong bi 401 permission denied.
-- Khi trien khai production that, can them Supabase Auth + thu hoi cac grant nay.
-- =============================================================================

drop policy if exists p_rfid_cards_select_anon_demo        on public.rfid_cards;
drop policy if exists p_parking_slots_update_anon_demo     on public.parking_slots;
drop policy if exists p_parking_sessions_update_anon_demo  on public.parking_sessions;

create policy p_rfid_cards_select_anon_demo
  on public.rfid_cards for select
  to anon
  using (true);

create policy p_parking_slots_update_anon_demo
  on public.parking_slots for update
  to anon
  using (true)
  with check (true);

create policy p_parking_sessions_update_anon_demo
  on public.parking_sessions for update
  to anon
  using (true)
  with check (true);

grant select on table public.rfid_cards to anon;
grant update on table public.parking_slots, public.parking_sessions to anon;
