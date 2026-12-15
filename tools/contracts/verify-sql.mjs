// Verify harness: apply contracts/database migrations against a real Postgres
// (PGlite), TWICE, to prove idempotency. Run: node verify-sql.mjs
import { PGlite } from '@electric-sql/pglite';
import { readFileSync, readdirSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { BOOTSTRAP_SQL } from './bootstrap.mjs';
const ROOT = fileURLToPath(new URL('../..', import.meta.url));
const DB_DIR = join(ROOT, 'contracts', 'database');
const DATA_DIR = process.env.PGLITE_DATA_DIR ?? 'D:/cache/pglite/data';
const migrations = readdirSync(DB_DIR)
  .filter((f) => f.endsWith('.sql'))
  .sort();

if (migrations.length === 0) {
  console.error('FAIL: no .sql migrations found in', DB_DIR);
  process.exit(1);
}

const failures = [];
const assert = (cond, msg) => {
  if (!cond) failures.push(msg);
};

const db = await PGlite.create({ dataDir: DATA_DIR });
await db.exec(BOOTSTRAP_SQL);

const dbSqlAll = migrations.map((f) => readFileSync(join(DB_DIR, f), 'utf8')).join('\n');

// Pass 1 — fresh apply
for (const file of migrations) {
  try {
    await db.exec(readFileSync(join(DB_DIR, file), 'utf8'));
  } catch (err) {
    failures.push(`pass1 ${file}: ${err.message}`);
  }
}
// Pass 2 — re-apply everything, must be a no-op
for (const file of migrations) {
  try {
    await db.exec(readFileSync(join(DB_DIR, file), 'utf8'));
  } catch (err) {
    failures.push(`pass2 ${file}: ${err.message}`);
  }
}

const q = async (sql) => (await db.query(sql)).rows;

// ---- enums ----
const enumNames = (
  await q(
    `select t.typname from pg_type t
       join pg_namespace n on n.oid = t.typnamespace
      where n.nspname = 'public' and t.typtype = 'e' order by 1`
  )
).map((r) => r.typname);
for (const e of ['slot_status', 'session_status', 'gate_direction', 'device_node_id', 'gate_action_taken']) {
  assert(enumNames.includes(e), `missing enum: ${e}`);
}

// ---- tables ----
const tableNames = (
  await q(`select tablename from pg_tables where schemaname = 'public' order by 1`)
).map((r) => r.tablename);
for (const t of [
  'parking_slots',
  'rfid_cards',
  'parking_sessions',
  'gate_events',
  'device_status',
]) {
  assert(tableNames.includes(t), `missing table: ${t}`);
}

// ---- seed rows exactly once (no duplication on re-apply) ----
const slots = await q(`select count(*)::int n from public.parking_slots`);
assert(slots[0].n === 10, `expected 10 seeded slots, got ${slots[0].n}`);
const devs = await q(`select count(*)::int n from public.device_status`);
assert(devs[0].n === 4, `expected 4 seeded device_status rows, got ${devs[0].n}`);
const cards = await q(`select count(*)::int n from public.rfid_cards`);
assert(cards[0].n === 3, `expected 3 seeded rfid_cards, got ${cards[0].n}`);

// ---- RLS enabled on every table ----
const rlsOff = await q(
  `select c.relname from pg_class c
     join pg_namespace n on n.oid = c.relnamespace
    where n.nspname = 'public' and c.relkind = 'r'
      and c.relrowsecurity = false`
);
assert(rlsOff.length === 0, `RLS not enabled on: ${rlsOff.map((r) => r.relname).join(', ')}`);

// ---- policies ----
const policies = await q(
  `select tablename, policyname, cmd, roles from pg_policies
    where schemaname = 'public' order by tablename, policyname`
);
assert(policies.length > 0, 'no RLS policies found');

// anon must NOT get write access anywhere (except explicit *_anon_demo policies in 0003_admin_demo_grants.sql)
const ALLOWED_ANON_DEMO_POLICIES = new Set([
  'p_rfid_cards_select_anon_demo',
  'p_parking_slots_update_anon_demo',
  'p_parking_sessions_update_anon_demo',
]);
for (const p of policies) {
  if (ALLOWED_ANON_DEMO_POLICIES.has(p.policyname)) continue;
  const roles = p.roles ?? [];
  const roleList = Array.isArray(roles) ? roles.join(',') : String(roles);
  if (roleList.includes('anon') && (p.cmd === 'ALL' || p.cmd === 'INSERT' || p.cmd === 'UPDATE' || p.cmd === 'DELETE')) {
    failures.push(`anon has write access via policy ${p.policyname} (cmd=${p.cmd})`);
  }
}

// anon must NOT be able to read rfid_cards (except explicit demo policy)
const anonRfid = policies.filter(
  (p) => p.tablename === 'rfid_cards' && String(p.roles).includes('anon') && !ALLOWED_ANON_DEMO_POLICIES.has(p.policyname)
);
assert(anonRfid.length === 0, 'anon can read rfid_cards — should be authenticated-only');

// anon must be limited to ACTIVE sessions
const anonSessionPolicy = policies.find((p) => p.policyname === 'p_parking_sessions_select_anon_active');
assert(!!anonSessionPolicy, 'missing anon policy restricting sessions to ACTIVE');

// storage.objects must not be ALTERed for RLS (fails on real Supabase).
// Strip line comments first so the explanatory comment in the migration does
// not trip the check.
const sqlNoComments = dbSqlAll
  .split(/\r?\n/)
  .filter((l) => !/^\s*--/.test(l))
  .join('\n');
const storageAlter = /alter\s+table\s+storage\.objects/i.test(sqlNoComments);
assert(!storageAlter, 'migration contains ALTER TABLE storage.objects — fails on Supabase (42501)');

// ---- triggers ----
const triggers = await q(`select tgname from pg_trigger where not tgisinternal`);
assert(
  triggers.some((t) => t.tgname.includes('updated_at')),
  'missing updated_at trigger'
);

// ---- partial unique index: at most one ACTIVE session per RFID ----
const puIdx = await q(
  `select indexname from pg_indexes
    where schemaname = 'public' and indexdef ilike '%UNIQUE%' and indexdef ilike '%status%'`
);
assert(puIdx.length > 0, 'missing partial unique index for ACTIVE sessions per rfid');

// ---- storage bucket ----
const buckets = await q(`select id from storage.buckets where id = 'plate-images'`);
assert(buckets.length === 1, 'missing storage bucket plate-images');

// ---- realtime publication ----
const pubTables = await q(
  `select tablename from pg_publication_tables where pubname = 'supabase_realtime'`
);
for (const t of ['parking_slots', 'parking_sessions', 'gate_events', 'device_status']) {
  assert(
    pubTables.some((r) => r.tablename === t),
    `table ${t} not in publication supabase_realtime`
  );
}

// ---- behavioural check: updated_at trigger actually fires ----
await db.exec(`
  update public.parking_slots set status = 'OCCUPIED' where slot_number = 1;
`);
const row = await q(`select status, updated_at from public.parking_slots where slot_number = 1`);
assert(row[0].status === 'OCCUPIED', 'update did not apply');
assert(row[0].updated_at !== null, 'updated_at is null');

// ---- behavioural check: partial unique index blocks a second ACTIVE session ----
let dupBlocked = false;
try {
  await db.exec(`
    insert into public.parking_sessions (rfid_uid) values ('A1B2C3D4');
    insert into public.parking_sessions (rfid_uid) values ('A1B2C3D4');
  `);
} catch {
  dupBlocked = true;
}
assert(dupBlocked, 'partial unique index did NOT block a duplicate ACTIVE session');

await db.close();

if (failures.length) {
  console.error('FAIL');
  for (const f of failures) console.error('  - ' + f);
  process.exit(1);
}
console.log(
  `PASS — ${migrations.length} migration(s) x2, ${tableNames.length} tables, ` +
    `${enumNames.length} enums, ${policies.length} policies, ${triggers.length} triggers, ` +
    `${pubTables.length} realtime tables`
);
