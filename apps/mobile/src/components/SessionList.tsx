/**
 * Danh sách phiên đang gửi — thẻ RFID, biển số, đồng hồ thời gian gửi, phí dự kiến.
 */

import { View, Text, StyleSheet } from 'react-native';
import type { ParkingSession } from '../lib/data.ts';
import { sessionDurationMinutes, sessionEstimatedFee } from '../lib/data.ts';
import { useAppTheme } from '../lib/theme.tsx';

interface SessionListProps {
  sessions: ParkingSession[];
  now: Date;
}

function formatDuration(minutes: number): string {
  const hours = Math.floor(minutes / 60);
  const rest = minutes % 60;
  if (hours === 0) return `${rest} phút`;
  return `${hours}g ${rest}p`;
}

function formatTime(iso: string): string {
  const d = new Date(iso);
  if (Number.isNaN(d.getTime())) return '—';
  return d.toLocaleString('vi-VN', {
    hour: '2-digit',
    minute: '2-digit',
    day: '2-digit',
    month: '2-digit',
  });
}

export function SessionList({ sessions, now }: SessionListProps) {
  const { colors } = useAppTheme();

  if (sessions.length === 0) {
    return (
      <View
        style={[
          styles.emptyBox,
          { backgroundColor: colors.surface, borderColor: colors.borderSubtle },
        ]}
      >
        <Text style={[styles.empty, { color: colors.inkMuted }]}>
          Hiện không có xe nào đang gửi trong bãi.
        </Text>
      </View>
    );
  }

  return (
    <View style={styles.list}>
      {sessions.map((item) => {
        const minutes = sessionDurationMinutes(item, now);
        const fee = sessionEstimatedFee(item, now);
        const isMismatch = item.status === 'ALERT_MISMATCH';
        const isUnverified = !item.plate_verified;

        return (
          <View
            key={item.id}
            style={[
              styles.card,
              {
                backgroundColor: colors.surface,
                borderColor: isMismatch
                  ? colors.occBorder
                  : isUnverified
                    ? colors.warnBorder
                    : colors.borderSubtle,
              },
            ]}
          >
            <View style={styles.row}>
              <View
                style={[
                  styles.plateTag,
                  { backgroundColor: colors.plateBg, borderColor: colors.plateBorder },
                ]}
              >
                <Text style={[styles.plateText, { color: colors.plateInk }]}>
                  {item.plate_in ?? 'Chưa đọc biển số'}
                </Text>
              </View>

              {isMismatch ? (
                <View
                  style={[
                    styles.pill,
                    { backgroundColor: colors.occBg, borderColor: colors.occBorder },
                  ]}
                >
                  <Text style={[styles.pillText, { color: colors.occInk }]}>Lệch biển số</Text>
                </View>
              ) : isUnverified ? (
                <View
                  style={[
                    styles.pill,
                    { backgroundColor: colors.warnBg, borderColor: colors.warnBorder },
                  ]}
                >
                  <Text style={[styles.pillText, { color: colors.warnInk }]}>Chưa xác minh</Text>
                </View>
              ) : (
                <View
                  style={[
                    styles.pill,
                    { backgroundColor: colors.freeBg, borderColor: colors.freeBorder },
                  ]}
                >
                  <Text style={[styles.pillText, { color: colors.freeInk }]}>Đang gửi</Text>
                </View>
              )}
            </View>

            <Text style={[styles.rfid, { color: colors.inkSecondary }]}>
              Thẻ RFID: {item.rfid_uid}
            </Text>

            <View style={styles.metricsRow}>
              <View style={styles.metric}>
                <Text style={[styles.metricLabel, { color: colors.inkMuted }]}>Giờ vào</Text>
                <Text style={[styles.metricValue, { color: colors.inkPrimary }]}>
                  {formatTime(item.time_in)}
                </Text>
              </View>
              <View style={styles.metric}>
                <Text style={[styles.metricLabel, { color: colors.inkMuted }]}>Thời gian</Text>
                <Text style={[styles.metricValue, { color: colors.inkPrimary }]}>
                  {formatDuration(minutes)}
                </Text>
              </View>
              <View style={styles.metric}>
                <Text style={[styles.metricLabel, { color: colors.inkMuted }]}>Phí tạm tính</Text>
                <Text style={[styles.metricValue, { color: colors.accent }]}>
                  {fee.toLocaleString('vi-VN')} đ
                </Text>
              </View>
            </View>
          </View>
        );
      })}
    </View>
  );
}

const styles = StyleSheet.create({
  list: {
    gap: 10,
  },
  card: {
    borderRadius: 14,
    padding: 14,
    borderWidth: 1,
    gap: 8,
  },
  row: {
    flexDirection: 'row',
    alignItems: 'center',
    justifyContent: 'space-between',
    gap: 8,
  },
  plateTag: {
    paddingHorizontal: 10,
    paddingVertical: 4,
    borderRadius: 6,
    borderWidth: 1.5,
  },
  plateText: {
    fontSize: 15,
    fontWeight: '800',
    fontVariant: ['tabular-nums'],
  },
  pill: {
    paddingHorizontal: 9,
    paddingVertical: 3,
    borderRadius: 999,
    borderWidth: 1,
  },
  pillText: {
    fontSize: 11,
    fontWeight: '700',
  },
  rfid: {
    fontSize: 12.5,
    fontVariant: ['tabular-nums'],
  },
  metricsRow: {
    flexDirection: 'row',
    justifyContent: 'space-between',
    gap: 8,
    marginTop: 4,
  },
  metric: {
    flex: 1,
    gap: 2,
  },
  metricLabel: {
    fontSize: 11,
  },
  metricValue: {
    fontSize: 13,
    fontWeight: '700',
    fontVariant: ['tabular-nums'],
  },
  emptyBox: {
    borderRadius: 14,
    borderWidth: 1,
    padding: 24,
    alignItems: 'center',
  },
  empty: {
    fontSize: 13.5,
    textAlign: 'center',
  },
});
