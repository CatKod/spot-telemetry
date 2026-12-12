/**
 * Màn hình chính của app Mobile — bản đồ 10 ô đỗ + tra cứu + phiên đang gửi + lịch sử.
 */

import { useMemo, useState } from 'react';
import { View, Text, StyleSheet, ScrollView, RefreshControl, Pressable } from 'react-native';
import { SafeAreaView } from 'react-native-safe-area-context';
import { StatusBar } from 'expo-status-bar';
import { SlotGrid } from '../src/components/SlotGrid.tsx';
import { SessionList } from '../src/components/SessionList.tsx';
import { EventLog } from '../src/components/EventLog.tsx';
import { LookupForm } from '../src/components/LookupForm.tsx';
import { UpdateBanner } from '../src/components/UpdateBanner.tsx';
import { useMobileDashboard, useNow } from '../src/lib/hooks.ts';
import { useAppTheme } from '../src/lib/theme.tsx';
import { useGithubAutoUpdater } from '../src/lib/updater.ts';

type Tab = 'map' | 'lookup' | 'sessions' | 'history';

const TABS: Array<{ key: Tab; label: string }> = [
  { key: 'map', label: 'Bản đồ' },
  { key: 'lookup', label: 'Tra cứu' },
  { key: 'sessions', label: 'Đang gửi' },
  { key: 'history', label: 'Lịch sử' },
];

export default function HomeScreen() {
  const { mode, colors, setMode } = useAppTheme();
  const { data, loading, error, refresh, realtime } = useMobileDashboard(10_000);
  const {
    state: updateState,
    checkForUpdates,
    triggerInstallOrDownload,
    dismiss: dismissUpdate,
  } = useGithubAutoUpdater({ autoDownloadOnAndroid: true });
  const now = useNow(1000);
  const [tab, setTab] = useState<Tab>('map');

  const overview = data?.overview ?? null;
  const sessions = useMemo(() => data?.sessions ?? [], [data]);
  const events = useMemo(() => data?.events ?? [], [data]);

  const totalSlots = overview && overview.totalSlots > 0 ? overview.totalSlots : 10;
  const freeCount = overview?.freeCount ?? 0;
  const occupiedCount = overview
    ? overview.slots.filter((s) => s.status === 'OCCUPIED').length
    : 0;
  const usedRatio = overview
    ? Math.min(100, Math.max(0, Math.round(((totalSlots - freeCount) / totalSlots) * 100)))
    : 0;

  return (
    <SafeAreaView style={[styles.safe, { backgroundColor: colors.canvas }]}>
      <StatusBar style={mode === 'dark' ? 'light' : 'dark'} />

      <View
        style={[
          styles.header,
          { backgroundColor: colors.surface, borderBottomColor: colors.borderSubtle },
        ]}
      >
        <View style={styles.brandRow}>
          <View style={styles.brandLeft}>
            <View style={[styles.brandMark, { backgroundColor: colors.accent }]}>
              <Text style={[styles.brandMarkText, { color: colors.inkInverse }]}>P</Text>
            </View>
            <View>
              <Text style={[styles.title, { color: colors.inkPrimary }]}>Spot Telemetry</Text>
              <Pressable
                onPress={() => void checkForUpdates({ manual: true })}
                hitSlop={6}
                accessibilityRole="button"
                accessibilityLabel="Kiểm tra bản cập nhật trên GitHub"
              >
                <Text style={[styles.subtitle, { color: colors.inkSecondary }]}>
                  {updateState.status === 'checking'
                    ? 'Đang kiểm tra cập nhật…'
                    : updateState.status === 'up-to-date'
                      ? `${updateState.currentTag} · Bản mới nhất`
                      : `${updateState.currentTag} · Chạm để kiểm tra cập nhật`}
                </Text>
              </Pressable>
            </View>
          </View>

          <View
            style={[
              styles.themeToggle,
              { backgroundColor: colors.muted, borderColor: colors.borderSubtle },
            ]}
            accessibilityRole="radiogroup"
            accessibilityLabel="Chọn giao diện sáng hoặc tối"
          >
            <Pressable
              onPress={() => setMode('light')}
              accessibilityRole="radio"
              accessibilityState={{ checked: mode === 'light' }}
              style={[
                styles.themeBtn,
                mode === 'light' && { backgroundColor: colors.surface },
              ]}
            >
              <Text
                style={[
                  styles.themeBtnText,
                  { color: mode === 'light' ? colors.inkPrimary : colors.inkSecondary },
                ]}
              >
                ☀ Sáng
              </Text>
            </Pressable>
            <Pressable
              onPress={() => setMode('dark')}
              accessibilityRole="radio"
              accessibilityState={{ checked: mode === 'dark' }}
              style={[
                styles.themeBtn,
                mode === 'dark' && { backgroundColor: colors.surface },
              ]}
            >
              <Text
                style={[
                  styles.themeBtnText,
                  { color: mode === 'dark' ? colors.inkPrimary : colors.inkSecondary },
                ]}
              >
                ☾ Tối
              </Text>
            </Pressable>
          </View>
        </View>

        {/* Hero Occupancy Card */}
        <View
          style={[
            styles.heroCard,
            {
              backgroundColor: colors.subtle,
              borderColor: overview?.full ? colors.occBorder : colors.borderSubtle,
            },
          ]}
        >
          <View style={styles.heroTop}>
            <View>
              <Text style={[styles.heroEyebrow, { color: colors.inkMuted }]}>
                CHỖ TRỐNG HIỆN TẠI
              </Text>
              <View style={styles.heroCountRow}>
                <Text
                  style={[
                    styles.heroCountBig,
                    { color: overview?.full ? colors.occInk : colors.freeInk },
                  ]}
                >
                  {overview ? freeCount : '—'}
                </Text>
                <Text style={[styles.heroCountTotal, { color: colors.inkMuted }]}>
                  / {totalSlots} ô
                </Text>
              </View>
            </View>

            <View style={styles.heroBadges}>
              {realtime.live ? (
                <View
                  style={[
                    styles.pill,
                    { backgroundColor: colors.freeBg, borderColor: colors.freeBorder },
                  ]}
                >
                  <Text style={[styles.pillText, { color: colors.freeInk }]}>● Trực tiếp</Text>
                </View>
              ) : null}
              <View
                style={[
                  styles.pill,
                  {
                    backgroundColor: overview?.full ? colors.occBg : colors.accentSoft,
                    borderColor: overview?.full ? colors.occBorder : colors.accentBorder,
                  },
                ]}
              >
                <Text
                  style={[
                    styles.pillText,
                    { color: overview?.full ? colors.occInk : colors.accent },
                  ]}
                >
                  {overview?.full ? 'BÃI ĐẦY' : `${occupiedCount} đang đỗ`}
                </Text>
              </View>
            </View>
          </View>

          <View style={[styles.progressTrack, { backgroundColor: colors.muted }]}>
            <View
              style={[
                styles.progressFill,
                {
                  width: `${usedRatio}%`,
                  backgroundColor: overview?.full ? colors.occDot : colors.accent,
                },
              ]}
            />
          </View>

          {overview?.full ? (
            <View
              style={[
                styles.fullBanner,
                { backgroundColor: colors.occBg, borderColor: colors.occBorder },
              ]}
            >
              <Text style={[styles.fullText, { color: colors.occInk }]}>
                BÃI ĐẦY (10/10) — Tạm ngừng mở cổng tự động
              </Text>
            </View>
          ) : null}
        </View>

        {/* Segmented Tab Bar */}
        <View
          style={[
            styles.tabBar,
            { backgroundColor: colors.muted, borderColor: colors.borderSubtle },
          ]}
          accessibilityRole="tablist"
        >
          {TABS.map((t) => {
            const active = tab === t.key;
            return (
              <Pressable
                key={t.key}
                onPress={() => setTab(t.key)}
                accessibilityRole="tab"
                accessibilityState={{ selected: active }}
                style={[
                  styles.tabItem,
                  active && { backgroundColor: colors.surface },
                ]}
              >
                <Text
                  style={[
                    styles.tabLabel,
                    { color: active ? colors.inkPrimary : colors.inkSecondary },
                  ]}
                >
                  {t.label}
                </Text>
              </Pressable>
            );
          })}
        </View>
      </View>

      <ScrollView
        style={styles.content}
        contentContainerStyle={styles.contentInner}
        refreshControl={
          <RefreshControl
            refreshing={loading}
            onRefresh={refresh}
            tintColor={colors.accent}
            colors={[colors.accent]}
          />
        }
      >
        <UpdateBanner
          state={updateState}
          onAction={() => void triggerInstallOrDownload()}
          onRetryCheck={() => void checkForUpdates({ manual: true })}
          onDismiss={dismissUpdate}
        />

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

        {tab === 'map' ? (
          overview ? (
            <SlotGrid slots={overview.slots} />
          ) : (
            <View
              style={[
                styles.emptyBox,
                { backgroundColor: colors.surface, borderColor: colors.borderSubtle },
              ]}
            >
              <Text style={[styles.emptyText, { color: colors.inkMuted }]}>
                Chưa tải được trạng thái ô đỗ. Kéo xuống để làm mới.
              </Text>
            </View>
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
  },
  header: {
    paddingHorizontal: 16,
    paddingTop: 10,
    paddingBottom: 12,
    borderBottomWidth: 1,
    gap: 12,
  },
  brandRow: {
    flexDirection: 'row',
    alignItems: 'center',
    justifyContent: 'space-between',
    gap: 10,
  },
  brandLeft: {
    flexDirection: 'row',
    alignItems: 'center',
    gap: 10,
  },
  brandMark: {
    width: 38,
    height: 38,
    borderRadius: 10,
    alignItems: 'center',
    justifyContent: 'center',
  },
  brandMarkText: {
    fontSize: 18,
    fontWeight: '800',
  },
  title: {
    fontSize: 17,
    fontWeight: '700',
    letterSpacing: -0.3,
  },
  subtitle: {
    fontSize: 12,
    marginTop: 1,
  },
  themeToggle: {
    flexDirection: 'row',
    padding: 3,
    borderRadius: 10,
    borderWidth: 1,
    gap: 2,
  },
  themeBtn: {
    paddingHorizontal: 9,
    paddingVertical: 5,
    borderRadius: 7,
  },
  themeBtnText: {
    fontSize: 12,
    fontWeight: '600',
  },
  heroCard: {
    borderRadius: 14,
    borderWidth: 1,
    padding: 14,
    gap: 10,
  },
  heroTop: {
    flexDirection: 'row',
    alignItems: 'flex-start',
    justifyContent: 'space-between',
    gap: 10,
  },
  heroEyebrow: {
    fontSize: 10.5,
    fontWeight: '700',
    letterSpacing: 0.7,
  },
  heroCountRow: {
    flexDirection: 'row',
    alignItems: 'baseline',
    gap: 6,
    marginTop: 2,
  },
  heroCountBig: {
    fontSize: 32,
    fontWeight: '800',
    fontVariant: ['tabular-nums'],
  },
  heroCountTotal: {
    fontSize: 15,
    fontWeight: '600',
    fontVariant: ['tabular-nums'],
  },
  heroBadges: {
    alignItems: 'flex-end',
    gap: 6,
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
  progressTrack: {
    height: 7,
    borderRadius: 999,
    overflow: 'hidden',
  },
  progressFill: {
    height: '100%',
    borderRadius: 999,
  },
  fullBanner: {
    borderRadius: 8,
    borderWidth: 1,
    paddingVertical: 7,
    paddingHorizontal: 10,
  },
  fullText: {
    fontSize: 12,
    fontWeight: '700',
    textAlign: 'center',
  },
  tabBar: {
    flexDirection: 'row',
    padding: 3,
    borderRadius: 11,
    borderWidth: 1,
    gap: 3,
  },
  tabItem: {
    flex: 1,
    paddingVertical: 8,
    borderRadius: 8,
    alignItems: 'center',
  },
  tabLabel: {
    fontSize: 12.5,
    fontWeight: '700',
  },
  content: {
    flex: 1,
  },
  contentInner: {
    padding: 16,
    paddingBottom: 32,
    gap: 14,
  },
  errorBox: {
    borderRadius: 10,
    borderWidth: 1,
    padding: 12,
  },
  errorText: {
    fontSize: 13,
    fontWeight: '600',
  },
  emptyBox: {
    borderRadius: 14,
    borderWidth: 1,
    padding: 24,
    alignItems: 'center',
  },
  emptyText: {
    fontSize: 13.5,
    textAlign: 'center',
  },
});
