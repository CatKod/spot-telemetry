/**
 * Form tra cứu xe đang gửi theo biển số hoặc 4 ký tự cuối thẻ RFID.
 */

import { useState } from 'react';
import { View, Text, TextInput, Pressable, StyleSheet } from 'react-native';
import type { ParkingSession } from '../lib/data.ts';
import {
  lookupActiveSession,
  sessionDurationMinutes,
  sessionEstimatedFee,
} from '../lib/data.ts';
import { useAppTheme } from '../lib/theme.tsx';

export interface LookupFormProps {
  now: Date;
}

const ERROR_MESSAGES: Record<string, string> = {
  'Nhap bien so hoac 4 so cuoi the RFID.':
    'Vui lòng nhập biển số xe hoặc 4 ký tự cuối thẻ RFID.',
  'Bien so qua dai (toi da 16 ky tu).': 'Biển số quá dài (tối đa 16 ký tự).',
  '4 so cuoi the RFID phai la 4 ky tu hex (0-9, A-F).':
    '4 ký tự cuối thẻ RFID phải gồm đúng 4 ký tự hệ 16 (0–9, A–F).',
};

function mapErrorMessage(error: string): string {
  return ERROR_MESSAGES[error] ?? error;
}

function formatDuration(minutes: number): string {
  const hours = Math.floor(minutes / 60);
  const rest = minutes % 60;
  if (hours === 0) return `${rest} phút`;
  return `${hours} giờ ${rest} phút`;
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

export function LookupForm({ now }: LookupFormProps) {
  const { colors } = useAppTheme();
  const [plate, setPlate] = useState('');
  const [rfidSuffix, setRfidSuffix] = useState('');
  const [loading, setLoading] = useState(false);
  const [hasSearched, setHasSearched] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const [sessions, setSessions] = useState<ParkingSession[]>([]);

  const showReset = plate.length > 0 || rfidSuffix.length > 0 || hasSearched;

  async function handleSearch() {
    if (loading) return;
    setLoading(true);
    setError(null);
    try {
      const result = await lookupActiveSession({
        plate: plate.trim() || undefined,
        rfidSuffix: rfidSuffix.trim() || undefined,
      });
      setHasSearched(true);
      if (result.error) {
        setError(mapErrorMessage(result.error));
        setSessions([]);
      } else {
        setSessions(result.sessions);
      }
    } finally {
      setLoading(false);
    }
  }

  function handleReset() {
    setPlate('');
    setRfidSuffix('');
    setHasSearched(false);
    setError(null);
    setSessions([]);
  }

  return (
    <View style={styles.container}>
      <View
        style={[
          styles.formCard,
          { backgroundColor: colors.surface, borderColor: colors.borderSubtle },
        ]}
      >
        <View>
          <Text style={[styles.heading, { color: colors.inkPrimary }]}>Tra cứu xe đang gửi</Text>
          <Text style={[styles.subheading, { color: colors.inkSecondary }]}>
            Nhập biển số xe hoặc 4 ký tự cuối thẻ RFID
          </Text>
        </View>

        <View style={styles.field}>
          <Text style={[styles.label, { color: colors.inkPrimary }]}>Biển số xe</Text>
          <TextInput
            style={[
              styles.input,
              {
                backgroundColor: colors.subtle,
                borderColor: colors.borderStrong,
                color: colors.inkPrimary,
              },
            ]}
            value={plate}
            onChangeText={setPlate}
            placeholder="VD: 51A-12345"
            placeholderTextColor={colors.inkMuted}
            maxLength={16}
            autoCapitalize="characters"
            autoCorrect={false}
            returnKeyType="search"
            editable={!loading}
            onSubmitEditing={handleSearch}
          />
        </View>

        <View style={styles.field}>
          <Text style={[styles.label, { color: colors.inkPrimary }]}>
            4 ký tự cuối thẻ RFID
          </Text>
          <TextInput
            style={[
              styles.input,
              {
                backgroundColor: colors.subtle,
                borderColor: colors.borderStrong,
                color: colors.inkPrimary,
              },
            ]}
            value={rfidSuffix}
            onChangeText={setRfidSuffix}
            placeholder="VD: 9A3F"
            placeholderTextColor={colors.inkMuted}
            maxLength={4}
            autoCapitalize="characters"
            autoCorrect={false}
            returnKeyType="search"
            editable={!loading}
            onSubmitEditing={handleSearch}
          />
        </View>

        <View style={styles.actions}>
          <Pressable
            style={({ pressed }) => [
              styles.primaryButton,
              { backgroundColor: colors.accent },
              loading && styles.disabled,
              pressed && !loading && styles.pressed,
            ]}
            onPress={handleSearch}
            disabled={loading}
          >
            <Text style={[styles.primaryButtonText, { color: colors.inkInverse }]}>
              {loading ? 'Đang tra cứu…' : 'Tra cứu xe'}
            </Text>
          </Pressable>

          {showReset ? (
            <Pressable
              style={({ pressed }) => [
                styles.secondaryButton,
                { backgroundColor: colors.subtle, borderColor: colors.borderStrong },
                pressed && !loading && styles.pressed,
              ]}
              onPress={handleReset}
              disabled={loading}
            >
              <Text style={[styles.secondaryButtonText, { color: colors.inkPrimary }]}>
                Nhập lại
              </Text>
            </Pressable>
          ) : null}
        </View>

        {error ? (
          <View
            style={[
              styles.errorBox,
              { backgroundColor: colors.occBg, borderColor: colors.occBorder },
            ]}
          >
            <Text style={[styles.errorText, { color: colors.occInk }]}>{error}</Text>
          </View>
        ) : null}
      </View>

      {hasSearched && !error ? (
        sessions.length === 0 ? (
          <View
            style={[
              styles.emptyBox,
              { backgroundColor: colors.surface, borderColor: colors.borderSubtle },
            ]}
          >
            <Text style={[styles.empty, { color: colors.inkMuted }]}>
              Không tìm thấy xe đang gửi khớp với thông tin đã nhập.
            </Text>
          </View>
        ) : (
          <View style={styles.results}>
            <Text style={[styles.resultsHeading, { color: colors.inkSecondary }]}>
              Tìm thấy {sessions.length} phiên đang gửi phù hợp
            </Text>
            {sessions.map((item) => {
              const minutes = sessionDurationMinutes(item, now);
              const fee = sessionEstimatedFee(item, now);
              return (
                <View
                  key={item.id}
                  style={[
                    styles.card,
                    { backgroundColor: colors.surface, borderColor: colors.borderSubtle },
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
                    {!item.plate_verified ? (
                      <View
                        style={[
                          styles.badgeWarn,
                          { backgroundColor: colors.warnBg, borderColor: colors.warnBorder },
                        ]}
                      >
                        <Text style={[styles.badgeWarnText, { color: colors.warnInk }]}>
                          Chưa xác minh
                        </Text>
                      </View>
                    ) : null}
                  </View>

                  <Text style={[styles.meta, { color: colors.inkSecondary }]}>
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
        )
      ) : null}
    </View>
  );
}

const styles = StyleSheet.create({
  container: {
    gap: 12,
  },
  formCard: {
    borderRadius: 16,
    padding: 16,
    borderWidth: 1,
    gap: 12,
  },
  heading: {
    fontSize: 16,
    fontWeight: '700',
  },
  subheading: {
    fontSize: 12.5,
    marginTop: 2,
  },
  field: {
    gap: 6,
  },
  label: {
    fontSize: 13,
    fontWeight: '600',
  },
  input: {
    borderWidth: 1,
    borderRadius: 10,
    paddingHorizontal: 12,
    paddingVertical: 10,
    fontSize: 15,
    fontWeight: '600',
  },
  actions: {
    flexDirection: 'row',
    gap: 10,
    marginTop: 2,
  },
  primaryButton: {
    flex: 1,
    borderRadius: 10,
    paddingVertical: 12,
    paddingHorizontal: 16,
    alignItems: 'center',
    justifyContent: 'center',
  },
  primaryButtonText: {
    fontSize: 14.5,
    fontWeight: '700',
  },
  secondaryButton: {
    borderWidth: 1,
    borderRadius: 10,
    paddingVertical: 12,
    paddingHorizontal: 16,
    alignItems: 'center',
    justifyContent: 'center',
  },
  secondaryButtonText: {
    fontSize: 14.5,
    fontWeight: '600',
  },
  disabled: {
    opacity: 0.55,
  },
  pressed: {
    opacity: 0.85,
  },
  errorBox: {
    borderWidth: 1,
    borderRadius: 10,
    padding: 10,
  },
  errorText: {
    fontSize: 13,
    fontWeight: '500',
  },
  results: {
    gap: 10,
  },
  resultsHeading: {
    fontSize: 13,
    fontWeight: '600',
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
  badgeWarn: {
    paddingHorizontal: 9,
    paddingVertical: 3,
    borderRadius: 999,
    borderWidth: 1,
  },
  badgeWarnText: {
    fontSize: 11,
    fontWeight: '700',
  },
  meta: {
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
    padding: 20,
    alignItems: 'center',
  },
  empty: {
    fontSize: 13.5,
    textAlign: 'center',
  },
});
