/**
 * Lịch sử ra/vào cổng gần nhất.
 */

import { View, Text, StyleSheet } from 'react-native';
import type { GateEvent } from '../lib/data.ts';
import { useAppTheme } from '../lib/theme.tsx';

interface EventLogProps {
  events: GateEvent[];
}

const ACTION_LABEL: Record<string, string> = {
  OPENED_AUTO: 'Tự động mở',
  OPENED_ADMIN: 'Admin mở cổng',
  DENIED_FULL: 'Bãi đầy',
  DENIED_MISMATCH: 'Lệch biển số',
};

function formatTime(iso: string): string {
  const d = new Date(iso);
  if (Number.isNaN(d.getTime())) return '—';
  return d.toLocaleString('vi-VN', {
    hour: '2-digit',
    minute: '2-digit',
    second: '2-digit',
    day: '2-digit',
    month: '2-digit',
  });
}

export function EventLog({ events }: EventLogProps) {
  const { colors } = useAppTheme();

  if (events.length === 0) {
    return (
      <View
        style={[
          styles.emptyBox,
          { backgroundColor: colors.surface, borderColor: colors.borderSubtle },
        ]}
      >
        <Text style={[styles.empty, { color: colors.inkMuted }]}>
          Chưa ghi nhận sự kiện quẹt thẻ nào tại cổng.
        </Text>
      </View>
    );
  }

  return (
    <View style={styles.list}>
      {events.map((item) => {
        const isIn = item.direction === 'IN';
        const isDenied =
          item.action_taken === 'DENIED_FULL' || item.action_taken === 'DENIED_MISMATCH';
        const isAdmin = item.action_taken === 'OPENED_ADMIN';

        const actionPalette = isDenied
          ? { bg: colors.occBg, border: colors.occBorder, ink: colors.occInk }
          : isAdmin
            ? { bg: colors.warnBg, border: colors.warnBorder, ink: colors.warnInk }
            : { bg: colors.freeBg, border: colors.freeBorder, ink: colors.freeInk };

        return (
          <View
            key={String(item.id)}
            style={[
              styles.card,
              { backgroundColor: colors.surface, borderColor: colors.borderSubtle },
            ]}
          >
            <View style={styles.topRow}>
              <View style={styles.leftGroup}>
                <View
                  style={[
                    styles.dirBadge,
                    {
                      backgroundColor: isIn ? colors.infoBg : colors.accentSoft,
                      borderColor: isIn ? colors.infoBorder : colors.accentBorder,
                    },
                  ]}
                >
                  <Text
                    style={[
                      styles.dirText,
                      { color: isIn ? colors.infoInk : colors.accent },
                    ]}
                  >
                    {isIn ? 'Vào' : 'Ra'}
                  </Text>
                </View>

                <Text style={[styles.plate, { color: colors.inkPrimary }]}>
                  {item.detected_plate ?? 'Chưa đọc biển số'}
                </Text>
              </View>

              <View
                style={[
                  styles.actionPill,
                  { backgroundColor: actionPalette.bg, borderColor: actionPalette.border },
                ]}
              >
                <Text style={[styles.actionText, { color: actionPalette.ink }]}>
                  {ACTION_LABEL[item.action_taken] ?? item.action_taken}
                </Text>
              </View>
            </View>

            <View style={styles.metaRow}>
              <Text style={[styles.meta, { color: colors.inkMuted }]}>
                {item.rfid_uid ? `Thẻ ${item.rfid_uid}` : 'Không có thẻ RFID'}
              </Text>
              <Text style={[styles.meta, { color: colors.inkMuted }]}>
                {formatTime(item.created_at)}
              </Text>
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
    padding: 13,
    borderWidth: 1,
    gap: 8,
  },
  topRow: {
    flexDirection: 'row',
    alignItems: 'center',
    justifyContent: 'space-between',
    gap: 8,
  },
  leftGroup: {
    flexDirection: 'row',
    alignItems: 'center',
    gap: 8,
    flexShrink: 1,
  },
  dirBadge: {
    paddingHorizontal: 8,
    paddingVertical: 3,
    borderRadius: 6,
    borderWidth: 1,
  },
  dirText: {
    fontSize: 11.5,
    fontWeight: '700',
  },
  plate: {
    fontSize: 14.5,
    fontWeight: '700',
    fontVariant: ['tabular-nums'],
  },
  actionPill: {
    paddingHorizontal: 9,
    paddingVertical: 3,
    borderRadius: 999,
    borderWidth: 1,
  },
  actionText: {
    fontSize: 11,
    fontWeight: '700',
  },
  metaRow: {
    flexDirection: 'row',
    justifyContent: 'space-between',
    gap: 8,
  },
  meta: {
    fontSize: 11.5,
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
