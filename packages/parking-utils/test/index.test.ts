import { test } from 'node:test';
import assert from 'node:assert/strict';
import {
  normalizePlate,
  levenshteinDistance,
  isPlateFuzzyMatch,
  matchPlate,
  countFreeSlots,
  calculateFee,
  durationMinutes,
} from '../src/index.ts';

test('normalizePlate: viet hoa va bo dau cach', () => {
  assert.equal(normalizePlate('51a-123.45'), '51A12345');
  assert.equal(normalizePlate(' 51A 12345 '), '51A12345');
  assert.equal(normalizePlate('!!!'), '');
});

test('levenshteinDistance: cac truong hop bien', () => {
  assert.equal(levenshteinDistance('', ''), 0);
  assert.equal(levenshteinDistance('abc', 'abc'), 0);
  assert.equal(levenshteinDistance('abc', 'abd'), 1);
  assert.equal(levenshteinDistance('abc', ''), 3);
  assert.equal(levenshteinDistance('kitten', 'sitting'), 3);
  assert.equal(levenshteinDistance('', 'abc'), 3);
});

test('levenshteinDistance: doi xung', () => {
  const pairs: Array<[string, string]> = [
    ['51A12345', '51A1234B'],
    ['abc', 'cba'],
    ['aaaa', 'aaab'],
  ];
  for (const [a, b] of pairs) {
    assert.equal(levenshteinDistance(a, b), levenshteinDistance(b, a), `${a} vs ${b}`);
  }
});

test('isPlateFuzzyMatch: chap nhan loi OCR 1 ky tu', () => {
  assert.equal(isPlateFuzzyMatch('51A12345', '51AB2345'), true);
  assert.equal(isPlateFuzzyMatch('51A12345', '51A1234O'), true);
  assert.equal(isPlateFuzzyMatch('51A12345', '51A12345'), true);
  assert.equal(isPlateFuzzyMatch('51A12345', '51B12456'), false);
  assert.equal(isPlateFuzzyMatch('', '51A12345'), false);
  assert.equal(isPlateFuzzyMatch('51A12345', ''), false);
});

test('isPlateFuzzyMatch: chuan hoa truoc khi so sanh', () => {
  assert.equal(isPlateFuzzyMatch('51a-12345', '51A12345'), true);
});

test('matchPlate: phan loai 4 trang thai nghiep vu', () => {
  assert.deepEqual(matchPlate('51A12345', '51A12345'), { kind: 'EXACT', distance: 0 });
  assert.deepEqual(matchPlate('51A12345', '51AB2345'), { kind: 'FUZZY', distance: 1 });
  assert.deepEqual(matchPlate('51A12345', '99Z99999'), { kind: 'MISMATCH', distance: 8 });
  assert.deepEqual(matchPlate(null, '51A12345'), { kind: 'UNKNOWN', distance: null });
  assert.deepEqual(matchPlate('51A12345', null), { kind: 'UNKNOWN', distance: null });
  assert.deepEqual(matchPlate(null, null), { kind: 'UNKNOWN', distance: null });
});

test('countFreeSlots: dem o trong', () => {
  assert.equal(countFreeSlots([true, false, true, false]), 2);
  assert.equal(countFreeSlots([true, true]), 0);
  assert.equal(countFreeSlots([]), 0);
});

test('calculateFee: moc phi theo gio', () => {
  const t0 = '2026-12-08T08:00:00Z';
  assert.equal(calculateFee(t0, '2026-12-08T08:30:00Z'), 2000);
  assert.equal(calculateFee(t0, '2026-12-08T09:00:00Z'), 2000);
  assert.equal(calculateFee(t0, '2026-12-08T09:01:00Z'), 3500);
  assert.equal(calculateFee(t0, '2026-12-08T10:00:00Z'), 3500);
  // 4.5 gio -> lam tron len 5 gio -> 2000 + 4*1500 = 8000
  assert.equal(calculateFee(t0, '2026-12-08T12:30:00Z'), 8000);
});

test('calculateFee: truong hop khong hop le', () => {
  const t0 = '2026-12-08T08:00:00Z';
  assert.equal(calculateFee(t0, '2026-12-08T07:00:00Z'), 0);
  assert.equal(calculateFee(t0, t0), 0);
});

test('durationMinutes: tinh phut gui', () => {
  const t0 = '2026-12-08T08:00:00Z';
  assert.equal(durationMinutes(t0, '2026-12-08T08:45:00Z'), 45);
  assert.equal(durationMinutes(t0, '2026-12-08T09:00:00Z'), 60);
  assert.equal(durationMinutes(t0, '2026-12-08T07:00:00Z'), 0);
});
