/**
 * Component sơ đồ 10 ô đỗ — 2 dãy × 5 ô (khớp 2 bộ cảm biến IR 5 mắt).
 */

import { View, Text, StyleSheet } from 'react-native';
import type { ParkingOverview } from '../lib/data.ts';
import { slotStatusLabel, splitSlotsByRow } from '../lib/data.ts';
import { useAppTheme, type ThemePalette } from '../lib/theme.tsx';

interface SlotGridProps {
  slots: ParkingOverview['slots'];
  highlightSlot?: number | null;
}

function slotColors(
  status: ParkingOverview['slots'][number]['status'],
  colors: ThemePalette,
) {
  switch (status) {
    case 'FREE':
      return { bg: colors.freeBg, border: colors.freeBorder, ink: colors.freeInk, dot: colors.freeDot };
    case 'OCCUPIED':
      return { bg: colors.occBg, border: colors.occBorder, ink: colors.occInk, dot: colors.occDot };
    case 'MAINTENANCE':
      return { bg: colors.warnBg, border: colors.warnBorder, ink: colors.warnInk, dot: colors.warnDot };
    default:
      return { bg: colors.subtle, border: colors.borderSubtle, ink: colors.inkSecondary, dot: colors.inkMuted };
  }
}

export function SlotGrid({ slots, highlightSlot = null }: SlotGridProps) {
  const { colors } = useAppTheme();
  const { row1, row2 } = splitSlotsByRow(slots);

  if (slots.length === 0) {
    return (
      <View
        style={[
          styles.card,
          { backgroundColor: colors.surface, borderColor: colors.borderSubtle },
        ]}
      >
        <Text style={[styles.empty, { color: colors.inkMuted }]}>
          Chưa có dữ liệu trạng thái ô đỗ.
        </Text>
      </View>
    );
  }

  function renderRow(row: ParkingOverview['slots'], rowTitle: string, rangeLabel: string) {
    return (
      <View style={styles.rowBlock}>
        <View style={styles.rowHeader}>
          <Text style={[styles.rowTitle, { color: colors.inkMuted }]}>{rowTitle}</Text>
          <Text style={[styles.rowRange, { color: colors.inkMuted }]}>{rangeLabel}</Text>
        </View>
        <View style={styles.row}>
          {row.map((slot) => {
            const palette = slotColors(slot.status, colors);
            const isHighlighted = highlightSlot === slot.slot_number;
            return (
              <View
                key={slot.slot_number}
                style={[
                  styles.slot,
                  {
                    backgroundColor: palette.bg,
                    borderColor: isHighlighted ? colors.accent : palette.border,
                    borderWidth: isHighlighted ? 2.5 : 1.5,
                  },
                  slot.is_locked && styles.slotLocked,
                ]}
                accessibilityLabel={`Ô ${slot.slot_number}: ${slotStatusLabel(slot.status)}${
                  slot.is_locked ? ', đang khóa' : ''
                }`}
              >
                <View style={[styles.ledBar, { backgroundColor: palette.dot }]} />
                <Text style={[styles.slotNumber, { color: colors.inkPrimary }]}>
                  {String(slot.slot_number).padStart(2, '0')}
                </Text>
                <Text style={[styles.slotStatus, { color: palette.ink }]} numberOfLines={1}>
                  {slotStatusLabel(slot.status)}
                </Text>
                {slot.is_locked ? <Text style={styles.slotLockIcon}>🔒</Text> : null}
              </View>
            );
          })}
        </View>
      </View>
    );
  }

  return (
    <View
      style={[
        styles.card,
        { backgroundColor: colors.surface, borderColor: colors.borderSubtle },
      ]}
    >
      <View style={styles.cardHeader}>
        <Text style={[styles.cardTitle, { color: colors.inkPrimary }]}>
          Sơ đồ 10 ô đỗ trực tiếp
        </Text>
        <View style={styles.legendRow}>
          <View style={styles.legendItem}>
            <View style={[styles.dot, { backgroundColor: colors.freeDot }]} />
            <Text style={[styles.legendText, { color: colors.inkSecondary }]}>Trống</Text>
          </View>
          <View style={styles.legendItem}>
            <View style={[styles.dot, { backgroundColor: colors.occDot }]} />
            <Text style={[styles.legendText, { color: colors.inkSecondary }]}>Đang đỗ</Text>
          </View>
          <View style={styles.legendItem}>
            <View style={[styles.dot, { backgroundColor: colors.warnDot }]} />
            <Text style={[styles.legendText, { color: colors.inkSecondary }]}>Bảo trì</Text>
          </View>
        </View>
      </View>

      <View
        style={[
          styles.schematic,
          { backgroundColor: colors.subtle, borderColor: colors.borderSubtle },
        ]}
      >
        {renderRow(row1, 'DÃY 1 · IR 1', 'Ô 01 – 05')}

        <View
          style={[
            styles.aisle,
            { backgroundColor: colors.aisle, borderColor: colors.borderStrong },
          ]}
        >
          <View
            style={[
              styles.gateBadge,
              { backgroundColor: colors.surface, borderColor: colors.borderSubtle },
            ]}
          >
            <Text style={[styles.gateBadgeText, { color: colors.accent }]}>
              CỔNG RFID · CAM
            </Text>
          </View>
          <Text style={[styles.aisleText, { color: colors.inkSecondary }]}>
            LỐI XE DI CHUYỂN
          </Text>
        </View>

        {renderRow(row2, 'DÃY 2 · IR 2', 'Ô 06 – 10')}
      </View>
    </View>
  );
}

const styles = StyleSheet.create({
  card: {
    borderRadius: 16,
    borderWidth: 1,
    padding: 14,
    gap: 12,
  },
  cardHeader: {
    gap: 8,
  },
  cardTitle: {
    fontSize: 16,
    fontWeight: '700',
  },
  legendRow: {
    flexDirection: 'row',
    gap: 14,
    flexWrap: 'wrap',
  },
  legendItem: {
    flexDirection: 'row',
    alignItems: 'center',
    gap: 5,
  },
  dot: {
    width: 8,
    height: 8,
    borderRadius: 4,
  },
  legendText: {
    fontSize: 12,
    fontWeight: '500',
  },
  schematic: {
    borderRadius: 12,
    borderWidth: 1,
    padding: 12,
    gap: 12,
  },
  rowBlock: {
    gap: 6,
  },
  rowHeader: {
    flexDirection: 'row',
    justifyContent: 'space-between',
    alignItems: 'center',
  },
  rowTitle: {
    fontSize: 10.5,
    fontWeight: '700',
    letterSpacing: 0.6,
  },
  rowRange: {
    fontSize: 10.5,
    fontWeight: '600',
    fontVariant: ['tabular-nums'],
  },
  row: {
    flexDirection: 'row',
    gap: 7,
  },
  slot: {
    flex: 1,
    minHeight: 74,
    borderRadius: 10,
    alignItems: 'center',
    justifyContent: 'space-between',
    paddingVertical: 8,
    paddingHorizontal: 3,
  },
  slotLocked: {
    opacity: 0.72,
  },
  ledBar: {
    width: 20,
    height: 3.5,
    borderRadius: 99,
  },
  slotNumber: {
    fontSize: 16,
    fontWeight: '800',
    fontVariant: ['tabular-nums'],
  },
  slotStatus: {
    fontSize: 10,
    fontWeight: '700',
    textAlign: 'center',
  },
  slotLockIcon: {
    position: 'absolute',
    top: 3,
    right: 4,
    fontSize: 10,
  },
  aisle: {
    flexDirection: 'row',
    alignItems: 'center',
    justifyContent: 'space-between',
    paddingVertical: 8,
    paddingHorizontal: 10,
    borderRadius: 8,
    borderWidth: 1,
    borderStyle: 'dashed',
  },
  gateBadge: {
    paddingHorizontal: 8,
    paddingVertical: 3,
    borderRadius: 6,
    borderWidth: 1,
  },
  gateBadgeText: {
    fontSize: 10,
    fontWeight: '800',
    letterSpacing: 0.4,
  },
  aisleText: {
    fontSize: 10.5,
    fontWeight: '700',
    letterSpacing: 0.5,
  },
  empty: {
    fontSize: 13.5,
    textAlign: 'center',
    paddingVertical: 16,
  },
});
