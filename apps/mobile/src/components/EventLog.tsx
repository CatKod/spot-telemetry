/**
 * Lich su ra/vao gan nhat.
 */

import { View, Text, StyleSheet, FlatList } from 'react-native';
import type { GateEvent } from '../lib/data.ts';

interface EventLogProps {
  events: GateEvent[];
}

const ACTION_LABEL: Record<string, string> = {
  OPENED_AUTO: 'Tự động mở',
  OPENED_ADMIN: 'Admin mở cổng',
  DENIED_FULL: 'Bãi đầy',
  DENIED_MISMATCH: 'Lệch biển số',
};

function actionColor(action: string): string {
  if (action === 'DENIED_FULL' || action === 'DENIED_MISMATCH') return '#b91c1c';
  return '#15803d';
}

export function EventLog({ events }: EventLogProps) {
  if (events.length === 0) {
    return <Text style={styles.empty}>Chưa có sự kiện nào.</Text>;
  }

  return (
    <FlatList
      data={events}
      keyExtractor={(item) => String(item.id)}
      contentContainerStyle={styles.list}
      ItemSeparatorComponent={() => <View style={styles.separator} />}
      renderItem={({ item }) => (
        <View style={styles.row}>
          <Text style={styles.direction}>{item.direction === 'IN' ? 'Vào' : 'Ra'}</Text>
          <View style={styles.body}>
            <Text style={styles.plate}>{item.detected_plate ?? 'Không đọc được biển số'}</Text>
            <Text style={[styles.action, { color: actionColor(item.action_taken) }]}>
              {ACTION_LABEL[item.action_taken] ?? item.action_taken}
            </Text>
            <Text style={styles.meta}>{formatTime(item.created_at)}</Text>
          </View>
        </View>
      )}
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
    gap: 8,
  },
  row: {
    flexDirection: 'row',
    alignItems: 'flex-start',
    gap: 12,
  },
  direction: {
    backgroundColor: '#1e293b',
    color: '#ffffff',
    fontSize: 12,
    fontWeight: '700',
    paddingHorizontal: 10,
    paddingVertical: 4,
    borderRadius: 6,
    overflow: 'hidden',
  },
  body: {
    flex: 1,
  },
  plate: {
    fontSize: 15,
    fontWeight: '600',
    color: '#0f172a',
  },
  action: {
    fontSize: 13,
    marginTop: 2,
  },
  meta: {
    fontSize: 12,
    color: '#64748b',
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
