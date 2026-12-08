/**
 * Form tra cuu xe dang gui theo bien so hoac 4 ky tu cuoi the RFID.
 */

import { useState } from 'react';
import { View, Text, TextInput, Pressable, StyleSheet } from 'react-native';
import type { ParkingSession } from '../lib/data.ts';
import {
  lookupActiveSession,
  sessionDurationMinutes,
  sessionEstimatedFee,
} from '../lib/data.ts';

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
  return d.toLocaleString('vi-VN', { hour12: false });
}

export function LookupForm({ now }: LookupFormProps) {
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
      <View style={styles.formCard}>
        <View style={styles.field}>
          <Text style={styles.label}>Biển số xe</Text>
          <TextInput
            style={styles.input}
            value={plate}
            onChangeText={setPlate}
            placeholder="VD: 51A-12345"
            placeholderTextColor="#64748b"
            maxLength={16}
            autoCapitalize="characters"
            autoCorrect={false}
            returnKeyType="search"
            editable={!loading}
            onSubmitEditing={handleSearch}
          />
        </View>

        <View style={styles.field}>
          <Text style={styles.label}>4 ký tự cuối thẻ RFID</Text>
          <TextInput
            style={styles.input}
            value={rfidSuffix}
            onChangeText={setRfidSuffix}
            placeholder="VD: 9A3F"
            placeholderTextColor="#64748b"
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
              loading && styles.primaryButtonDisabled,
              pressed && !loading && styles.primaryButtonPressed,
            ]}
            onPress={handleSearch}
            disabled={loading}
          >
            <Text style={styles.primaryButtonText}>
              {loading ? 'Đang tra cứu…' : 'Tra cứu xe'}
            </Text>
          </Pressable>

          {showReset ? (
            <Pressable
              style={({ pressed }) => [
                styles.secondaryButton,
                pressed && !loading && styles.secondaryButtonPressed,
              ]}
              onPress={handleReset}
              disabled={loading}
            >
              <Text style={styles.secondaryButtonText}>Nhập lại</Text>
            </Pressable>
          ) : null}
        </View>

        {error ? (
          <View style={styles.errorBox}>
            <Text style={styles.errorText}>{error}</Text>
          </View>
        ) : null}
      </View>

      {hasSearched && !error ? (
        sessions.length === 0 ? (
          <Text style={styles.empty}>
            Không tìm thấy xe đang gửi khớp với thông tin đã nhập. Vui lòng kiểm tra lại biển số hoặc 4 ký tự cuối thẻ RFID.
          </Text>
        ) : (
          <View style={styles.results}>
            <Text style={styles.resultsHeading}>
              Tìm thấy {sessions.length} phiên đang gửi phù hợp
            </Text>
            {sessions.map((item) => {
              const minutes = sessionDurationMinutes(item, now);
              const fee = sessionEstimatedFee(item, now);
              return (
                <View key={item.id} style={styles.card}>
                  <View style={styles.row}>
                    <Text style={styles.plate}>
                      {item.plate_in ?? 'Chưa đọc được biển số'}
                    </Text>
                    {item.plate_verified ? null : (
                      <Text style={styles.badgeWarn}>Chưa xác minh</Text>
                    )}
                  </View>
                  <Text style={styles.meta}>Thẻ RFID: {item.rfid_uid}</Text>
                  <Text style={styles.meta}>Vào lúc: {formatTime(item.time_in)}</Text>
                  <Text style={styles.meta}>
                    Đang gửi: {formatDuration(minutes)} · Phí dự kiến:{' '}
                    {fee.toLocaleString('vi-VN')} VND
                  </Text>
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
    backgroundColor: '#ffffff',
    borderRadius: 12,
    padding: 14,
    borderWidth: 1,
    borderColor: '#e2e8f0',
    gap: 12,
  },
  field: {
    gap: 6,
  },
  label: {
    fontSize: 13,
    fontWeight: '600',
    color: '#0f172a',
  },
  input: {
    backgroundColor: '#ffffff',
    borderWidth: 1,
    borderColor: '#e2e8f0',
    borderRadius: 10,
    paddingHorizontal: 12,
    paddingVertical: 10,
    fontSize: 15,
    color: '#0f172a',
  },
  actions: {
    flexDirection: 'row',
    gap: 10,
    marginTop: 2,
  },
  primaryButton: {
    flex: 1,
    backgroundColor: '#0f172a',
    borderRadius: 10,
    paddingVertical: 12,
    paddingHorizontal: 16,
    alignItems: 'center',
    justifyContent: 'center',
  },
  primaryButtonDisabled: {
    opacity: 0.6,
  },
  primaryButtonPressed: {
    opacity: 0.85,
  },
  primaryButtonText: {
    color: '#ffffff',
    fontSize: 15,
    fontWeight: '600',
  },
  secondaryButton: {
    backgroundColor: '#ffffff',
    borderWidth: 1,
    borderColor: '#e2e8f0',
    borderRadius: 10,
    paddingVertical: 12,
    paddingHorizontal: 16,
    alignItems: 'center',
    justifyContent: 'center',
  },
  secondaryButtonPressed: {
    backgroundColor: '#f8fafc',
  },
  secondaryButtonText: {
    color: '#0f172a',
    fontSize: 15,
    fontWeight: '600',
  },
  errorBox: {
    backgroundColor: '#fef2f2',
    borderWidth: 1,
    borderColor: '#fecaca',
    borderRadius: 10,
    padding: 10,
  },
  errorText: {
    color: '#b91c1c',
    fontSize: 13,
  },
  results: {
    gap: 10,
  },
  resultsHeading: {
    fontSize: 14,
    fontWeight: '600',
    color: '#0f172a',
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
  empty: {
    color: '#64748b',
    fontSize: 14,
    textAlign: 'center',
    marginTop: 4,
  },
});
