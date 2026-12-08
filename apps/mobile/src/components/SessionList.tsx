/**
 * Danh sach phien dang gui — the RFID, bien so, dong ho thoi gian gui, phi du kien.
 */

import { View, Text, StyleSheet, FlatList } from 'react-native';
import type { ParkingSession } from '../lib/data.ts';
import { sessionDurationMinutes, sessionEstimatedFee } from '../lib/data.ts';

interface SessionListProps {
  sessions: ParkingSession[];
  now: Date;
}

function formatDuration(minutes: number): string {
  const hours = Math.floor(minutes / 60);
  const rest = minutes % 60;
  if (hours === 0) return `${rest} phút`;
  return `${hours} giờ ${rest} phút`;
}

export function SessionList({ sessions, now }: SessionListProps) {
  if (sessions.length === 0) {
    return <Text style={styles.empty}>Hiện không có xe nào đang gửi.</Text>;
  }

  return (
    <FlatList
      data={sessions}
      keyExtractor={(item) => item.id}
      contentContainerStyle={styles.list}
      ItemSeparatorComponent={() => <View style={styles.separator} />}
      renderItem={({ item }) => {
        const minutes = sessionDurationMinutes(item, now);
        const fee = sessionEstimatedFee(item, now);
        return (
          <View style={styles.card}>
            <View style={styles.row}>
              <Text style={styles.plate}>{item.plate_in ?? 'Chưa đọc được biển số'}</Text>
              {item.plate_verified ? null : <Text style={styles.badgeWarn}>Chưa xác minh</Text>}
            </View>
            <Text style={styles.meta}>Thẻ RFID: {item.rfid_uid}</Text>
            <Text style={styles.meta}>Vào lúc: {formatTime(item.time_in)}</Text>
            <Text style={styles.meta}>
              Đang gửi: {formatDuration(minutes)} · Phí dự kiến: {fee.toLocaleString('vi-VN')} VND
            </Text>
          </View>
        );
      }}
    />
  );
}

function formatTime(iso: string): string {
  const d = new Date(iso);
  if (Number.isNaN(d.getTime())) return '—';
  return d.toLocaleString('vi-VN', { hour12: false });
}

const styles = StyleSheet.create({
  list: {
    gap: 10,
  },
  card: {
    backgroundColor: '#ffffff',
    borderRadius: 12,
    padding: 14,
    borderWidth: 1,
    borderColor: '#e2e8f0',
  },
  row: {
    flexDirection: 'row',
    alignItems: 'center',
    justifyContent: 'space-between',
    marginBottom: 6,
  },
  plate: {
    fontSize: 18,
    fontWeight: '700',
    color: '#0f172a',
  },
  badgeWarn: {
    backgroundColor: '#fef3c7',
    color: '#92400e',
    fontSize: 11,
    fontWeight: '600',
    paddingHorizontal: 8,
    paddingVertical: 3,
    borderRadius: 999,
    overflow: 'hidden',
  },
  meta: {
    fontSize: 13,
    color: '#475569',
    marginTop: 2,
  },
  separator: {
    height: 1,
    backgroundColor: '#e2e8f0',
  },
  empty: {
    color: '#64748b',
    fontSize: 14,
    textAlign: 'center',
    marginTop: 12,
  },
});
