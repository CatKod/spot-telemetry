/**
 * Component bang 10 o do — 2 hang x 5 o.
 *
 * Dung chung cho ca man hinh "Ban do" va man hinh chi tiet.
 */

import { View, Text, StyleSheet } from 'react-native';
import type { ParkingOverview } from '../lib/data.ts';
import { slotStatusLabel, splitSlotsByRow } from '../lib/data.ts';

interface SlotGridProps {
  slots: ParkingOverview['slots'];
  /** Highlight o dang duoc chon (VD: khi tra cuu phien). */
  highlightSlot?: number | null;
}

function slotColor(status: ParkingOverview['slots'][number]['status']): string {
  switch (status) {
    case 'FREE':
      return '#16a34a';
    case 'OCCUPIED':
      return '#dc2626';
    case 'MAINTENANCE':
      return '#d97706';
    default:
      return '#64748b';
  }
}

export function SlotGrid({ slots, highlightSlot = null }: SlotGridProps) {
  const { row1, row2 } = splitSlotsByRow(slots);
  const rows = [row1, row2];

  return (
    <View style={styles.wrapper}>
      {rows.map((row, rowIndex) => (
        <View key={`row-${rowIndex}`} style={styles.row}>
          {row.map((slot) => {
            const isHighlighted = highlightSlot === slot.slot_number;
            return (
              <View
                key={slot.slot_number}
                style={[
                  styles.slot,
                  { backgroundColor: slotColor(slot.status) },
                  slot.is_locked && styles.slotLocked,
                  isHighlighted && styles.slotHighlighted,
                ]}
                accessibilityLabel={`Ô ${slot.slot_number}: ${slotStatusLabel(slot.status)}${
                  slot.is_locked ? ', đang khóa' : ''
                }`}
              >
                <Text style={styles.slotNumber}>{slot.slot_number}</Text>
                <Text style={styles.slotStatus}>{slotStatusLabel(slot.status)}</Text>
                {slot.is_locked ? <Text style={styles.slotLockIcon}>🔒</Text> : null}
              </View>
            );
          })}
        </View>
      ))}
      {slots.length === 0 ? (
        <Text style={styles.empty}>Chưa có dữ liệu trạng thái ô đỗ.</Text>
      ) : null}
    </View>
  );
}

const styles = StyleSheet.create({
  wrapper: {
    gap: 10,
  },
  row: {
    flexDirection: 'row',
    gap: 8,
  },
  slot: {
    flex: 1,
    aspectRatio: 1,
    borderRadius: 10,
    alignItems: 'center',
    justifyContent: 'center',
    padding: 4,
  },
  slotLocked: {
    opacity: 0.65,
  },
  slotHighlighted: {
    borderWidth: 3,
    borderColor: '#ffffff',
  },
  slotNumber: {
    color: '#ffffff',
    fontSize: 18,
    fontWeight: '700',
  },
  slotStatus: {
    color: '#ffffff',
    fontSize: 11,
    marginTop: 2,
    textAlign: 'center',
  },
  slotLockIcon: {
    position: 'absolute',
    top: 4,
    right: 6,
    fontSize: 12,
  },
  empty: {
    color: '#64748b',
    fontSize: 13,
    textAlign: 'center',
    marginTop: 8,
  },
});
