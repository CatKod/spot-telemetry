/**
 * Man hinh chinh cua app Mobile — ban do 10 o do + phien dang gui + lich su.
 */

import { useMemo, useState } from 'react';
import { View, Text, StyleSheet, ScrollView, RefreshControl } from 'react-native';
import { SafeAreaView } from 'react-native-safe-area-context';
import { StatusBar } from 'expo-status-bar';
import { SlotGrid } from '../src/components/SlotGrid.tsx';
import { SessionList } from '../src/components/SessionList.tsx';
import { EventLog } from '../src/components/EventLog.tsx';
import { LookupForm } from '../src/components/LookupForm.tsx';
import { useMobileDashboard, useNow } from '../src/lib/hooks.ts';

type Tab = 'map' | 'lookup' | 'sessions' | 'history';

const TABS: Array<{ key: Tab; label: string }> = [
  { key: 'map', label: 'Bản đồ' },
  { key: 'lookup', label: 'Tra cứu' },
  { key: 'sessions', label: 'Xe đang gửi' },
  { key: 'history', label: 'Lịch sử' },
];

export default function HomeScreen() {
  const { data, loading, error, refresh, realtime } = useMobileDashboard(10_000);
  const now = useNow(1000);
  const [tab, setTab] = useState<Tab>('map');

  const overview = data?.overview ?? null;
  const sessions = useMemo(() => data?.sessions ?? [], [data]);
  const events = useMemo(() => data?.events ?? [], [data]);

  return (
    <SafeAreaView style={styles.safe}>
      <StatusBar style="dark" />
      <View style={styles.header}>
        <Text style={styles.title}>Bãi đỗ xe thông minh</Text>
        <Text style={styles.subtitle}>
          {overview
            ? `Còn trống: ${overview.freeCount} / ${overview.totalSlots}`
            : 'Đang tải trạng thái…'}
        </Text>
        {overview?.full ? (
          <View style={styles.fullBanner}>
            <Text style={styles.fullText}>BÃI ĐẦY — không còn chỗ trống</Text>
          </View>
        ) : null}
        {realtime.live ? (
          <View style={styles.liveBadge}>
            <Text style={styles.liveText}>● Đang nhận dữ liệu trực tiếp</Text>
          </View>
        ) : null}
      </View>

      <View style={styles.tabRow}>
        {TABS.map((t) => (
          <Text
            key={t.key}
            onPress={() => setTab(t.key)}
            style={[styles.tab, tab === t.key && styles.tabActive]}
          >
            {t.label}
          </Text>
        ))}
      </View>

      <ScrollView
        style={styles.content}
        refreshControl={<RefreshControl refreshing={loading} onRefresh={refresh} />}
      >
        {error ? <Text style={styles.error}>{error}</Text> : null}

        {tab === 'map' ? (
          overview ? (
            <SlotGrid slots={overview.slots} />
          ) : (
            <Text style={styles.empty}>Chưa tải được trạng thái ô đỗ.</Text>
          )
        ) : null}

        {tab === 'lookup' ? <LookupForm now={now} /> : null}

        {tab === 'sessions' ? <SessionList sessions={sessions} now={now} /> : null}

        {tab === 'history' ? <EventLog events={events} /> : null}
      </ScrollView>
    </SafeAreaView>
  );
}

const styles = StyleSheet.create({
  safe: {
    flex: 1,
    backgroundColor: '#f8fafc',
  },
  header: {
    paddingHorizontal: 20,
    paddingTop: 12,
    paddingBottom: 8,
  },
  title: {
    fontSize: 22,
    fontWeight: '700',
    color: '#0f172a',
  },
  subtitle: {
    fontSize: 15,
    color: '#475569',
    marginTop: 4,
  },
  fullBanner: {
    backgroundColor: '#dc2626',
    borderRadius: 8,
    paddingVertical: 8,
    paddingHorizontal: 12,
    marginTop: 8,
  },
  fullText: {
    color: '#ffffff',
    fontWeight: '700',
    textAlign: 'center',
    fontSize: 14,
  },
  liveBadge: {
    backgroundColor: '#dcfce7',
    borderRadius: 999,
    paddingVertical: 4,
    paddingHorizontal: 10,
    marginTop: 8,
    alignSelf: 'flex-start',
  },
  liveText: {
    color: '#15803d',
    fontSize: 12,
    fontWeight: '600',
  },
  tabRow: {
    flexDirection: 'row',
    gap: 8,
    paddingHorizontal: 20,
    paddingVertical: 8,
  },
  tab: {
    paddingHorizontal: 14,
    paddingVertical: 7,
    borderRadius: 999,
    backgroundColor: '#e2e8f0',
    color: '#334155',
    fontSize: 13,
    fontWeight: '600',
    overflow: 'hidden',
  },
  tabActive: {
    backgroundColor: '#0f172a',
    color: '#ffffff',
  },
  content: {
    flex: 1,
    paddingHorizontal: 20,
    paddingBottom: 24,
  },
  error: {
    color: '#b91c1c',
    fontSize: 13,
    marginBottom: 8,
  },
  empty: {
    color: '#64748b',
    fontSize: 14,
    textAlign: 'center',
    marginTop: 16,
  },
});
