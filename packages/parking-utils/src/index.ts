export function normalizePlate(plate: string): string {
  return plate.toUpperCase().replace(/[^A-Z0-9]/g, '');
}

/**
 * Tinh khoang cach Levenshtein de chiu sai so OCR nhe (VD: 8 vs B, 0 vs O) khi doi chieu bien so ra/vao.
 *
 * Chu thuong: hai bien so duoc xem la khop neu khoang cach <= 1.
 */
export function levenshteinDistance(a: string, b: string): number {
  const m = a.length;
  const n = b.length;

  // dp[i][j] = khoang cach bien doi toi da toi i ky tu dau a, j ky tu dau b
  const dp: number[][] = Array.from({ length: m + 1 }, () => new Array<number>(n + 1).fill(0));

  for (let i = 0; i <= m; i++) dp[i]![0] = i;
  for (let j = 0; j <= n; j++) dp[0]![j] = j;

  for (let i = 1; i <= m; i++) {
    for (let j = 1; j <= n; j++) {
      const cost = a[i - 1] === b[j - 1] ? 0 : 1;
      const del = dp[i - 1]![j]! + 1;
      const ins = dp[i]![j - 1]! + 1;
      const sub = dp[i - 1]![j - 1]! + cost;
      dp[i]![j] = Math.min(del, ins, sub);
    }
  }
  return dp[m]![n]!;
}

/**
 * Kiem tra 2 bien so co khop khong, chap nhan sai 1 ky tu OCR.
 * Moi chuan hoa (viet hoa, bo dau cach) truocc khi so sanh.
 */
export function isPlateFuzzyMatch(plateIn: string, plateOut: string, maxDistance = 1): boolean {
  const normA = normalizePlate(plateIn);
  const normB = normalizePlate(plateOut);
  if (!normA || !normB) return false;
  return levenshteinDistance(normA, normB) <= maxDistance;
}

/** So o trong trong 10 o do, tu mang trang thai cua ESP32-S3. */
export function countFreeSlots(occupied: boolean[]): number {
  return occupied.filter((o) => !o).length;
}

/**
 * So sanh bien so theo quy tac nghiep vu: chinh xac -> khop; lech <= 1 ky tu
 * (loi OCR) -> khop co canh bao; lech nhieu -> khong khop.
 */
export type PlateMatchKind = 'EXACT' | 'FUZZY' | 'MISMATCH' | 'UNKNOWN';

export interface PlateMatchResult {
  kind: PlateMatchKind;
  distance: number | null;
}

export function matchPlate(plateIn: string | null, plateOut: string | null, maxDistance = 1): PlateMatchResult {
  if (!plateIn || !plateOut) return { kind: 'UNKNOWN', distance: null };
  const normA = normalizePlate(plateIn);
  const normB = normalizePlate(plateOut);
  if (!normA || !normB) return { kind: 'UNKNOWN', distance: null };
  const distance = levenshteinDistance(normA, normB);
  if (distance === 0) return { kind: 'EXACT', distance };
  if (distance <= maxDistance) return { kind: 'FUZZY', distance };
  return { kind: 'MISMATCH', distance };
}

/**
 * Tinh phi gui xe. Moc thoi gian: 2.000 VND cho gio dau, 1.500 VND/gio tiep.
 * Lam tron len theo gio.
 */
export function calculateFee(timeIn: string | Date, timeOut: string | Date, ratePerHour = 1500, firstHour = 2000): number {
  const start = timeIn instanceof Date ? timeIn : new Date(timeIn);
  const end = timeOut instanceof Date ? timeOut : new Date(timeOut);
  const ms = end.getTime() - start.getTime();
  if (!Number.isFinite(ms) || ms <= 0) return 0;
  const hours = Math.ceil(ms / 3_600_000);
  if (hours <= 1) return firstHour;
  return firstHour + (hours - 1) * ratePerHour;
}

/** Thoi luong gui xe theo phut. */
export function durationMinutes(timeIn: string | Date, timeOut: string | Date): number {
  const start = timeIn instanceof Date ? timeIn : new Date(timeIn);
  const end = timeOut instanceof Date ? timeOut : new Date(timeOut);
  const ms = end.getTime() - start.getTime();
  if (!Number.isFinite(ms) || ms < 0) return 0;
  return Math.floor(ms / 60_000);
}
