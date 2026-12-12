/**
 * Thanh thông báo & tiến độ tự động cập nhật từ GitHub Releases.
 */

import { View, Text, Pressable, StyleSheet, Platform, Linking } from 'react-native';
import type { UpdaterState } from '../lib/updater.ts';
import { useAppTheme } from '../lib/theme.tsx';

interface UpdateBannerProps {
  state: UpdaterState;
  onAction: () => void;
  onRetryCheck: () => void;
  onDismiss: () => void;
}

function formatSize(bytes: number | null): string | null {
  if (!bytes || bytes <= 0) return null;
  const mb = bytes / (1024 * 1024);
  return `${mb.toFixed(1)} MB`;
}

export function UpdateBanner({
  state,
  onAction,
  onRetryCheck,
  onDismiss,
}: UpdateBannerProps) {
  const { colors } = useAppTheme();

  if (state.dismissed) return null;

  if (state.status === 'error' && state.error) {
    return (
      <View
        style={[
          styles.card,
          { backgroundColor: colors.occBg, borderColor: colors.occBorder },
        ]}
      >
        <View style={styles.headerRow}>
          <Text style={[styles.title, { color: colors.occInk }]}>
            Lỗi cập nhật từ GitHub
          </Text>
          <Pressable onPress={onDismiss} hitSlop={8}>
            <Text style={[styles.dismissText, { color: colors.occInk }]}>Đóng</Text>
          </Pressable>
        </View>
        <Text style={[styles.desc, { color: colors.occInk }]}>{state.error}</Text>
        <View style={styles.actions}>
          <Pressable
            onPress={state.update ? onAction : onRetryCheck}
            style={[styles.primaryBtn, { backgroundColor: colors.occDot }]}
          >
            <Text style={styles.primaryBtnWhite}>Thử lại</Text>
          </Pressable>
          {state.update ? (
            <Pressable
              onPress={() => void Linking.openURL(state.update!.downloadUrl)}
              style={[
                styles.secondaryBtn,
                { borderColor: colors.occBorder, backgroundColor: colors.surface },
              ]}
            >
              <Text style={[styles.secondaryBtnText, { color: colors.occInk }]}>
                Mở trình duyệt
              </Text>
            </Pressable>
          ) : null}
        </View>
      </View>
    );
  }

  if (
    !state.update ||
    (state.status !== 'available' &&
      state.status !== 'downloading' &&
      state.status !== 'ready-to-install')
  ) {
    return null;
  }

  const isDownloading = state.status === 'downloading';
  const isReady = state.status === 'ready-to-install';
  const sizeLabel = formatSize(state.update.assetSizeBytes);
  const isAndroidApk =
    Platform.OS === 'android' &&
    Boolean(state.update.assetName?.toLowerCase().endsWith('.apk'));

  const actionLabel = isReady
    ? 'Cài đặt bản đã tải'
    : isAndroidApk
      ? 'Tải & Cài đặt ngay'
      : Platform.OS === 'ios'
        ? 'Tải IPA trên GitHub'
        : 'Mở trang Release';

  return (
    <View
      style={[
        styles.card,
        { backgroundColor: colors.accentSoft, borderColor: colors.accentBorder },
      ]}
    >
      <View style={styles.headerRow}>
        <View style={styles.titleGroup}>
          <Text style={[styles.title, { color: colors.inkPrimary }]}>
            {isDownloading
              ? `Đang tải bản mới (${state.progress}%)`
              : isReady
                ? 'Đã tải xong bản cập nhật'
                : 'Có bản cập nhật mới trên GitHub'}
          </Text>
          <Text style={[styles.versionLine, { color: colors.inkSecondary }]}>
            {state.currentTag} → {state.update.tag}
            {sizeLabel ? ` · ${sizeLabel}` : ''}
          </Text>
        </View>

        {!isDownloading ? (
          <Pressable onPress={onDismiss} hitSlop={8}>
            <Text style={[styles.dismissText, { color: colors.inkMuted }]}>Để sau</Text>
          </Pressable>
        ) : null}
      </View>

      {isDownloading ? (
        <View style={[styles.progressTrack, { backgroundColor: colors.muted }]}>
          <View
            style={[
              styles.progressFill,
              { width: `${state.progress}%`, backgroundColor: colors.accent },
            ]}
          />
        </View>
      ) : (
        <>
          {Platform.OS === 'ios' ? (
            <Text style={[styles.desc, { color: colors.inkSecondary }]}>
              iOS không cho phép tự cài đặt trực tiếp. Bấm nút bên dưới để tải file IPA mới rồi cài qua Sideloadly / AltStore.
            </Text>
          ) : null}

          <View style={styles.actions}>
            <Pressable
              onPress={onAction}
              style={[styles.primaryBtn, { backgroundColor: colors.accent }]}
            >
              <Text style={[styles.primaryBtnText, { color: colors.inkInverse }]}>
                {actionLabel}
              </Text>
            </Pressable>

            <Pressable
              onPress={() => void Linking.openURL(state.update!.releaseUrl)}
              style={[
                styles.secondaryBtn,
                { borderColor: colors.borderStrong, backgroundColor: colors.surface },
              ]}
            >
              <Text style={[styles.secondaryBtnText, { color: colors.inkPrimary }]}>
                Xem chi tiết
              </Text>
            </Pressable>
          </View>
        </>
      )}
    </View>
  );
}

const styles = StyleSheet.create({
  card: {
    borderRadius: 14,
    borderWidth: 1,
    padding: 13,
    gap: 10,
  },
  headerRow: {
    flexDirection: 'row',
    alignItems: 'flex-start',
    justifyContent: 'space-between',
    gap: 8,
  },
  titleGroup: {
    flex: 1,
    gap: 2,
  },
  title: {
    fontSize: 13.5,
    fontWeight: '700',
  },
  versionLine: {
    fontSize: 11.5,
    fontWeight: '600',
    fontVariant: ['tabular-nums'],
  },
  dismissText: {
    fontSize: 12,
    fontWeight: '600',
  },
  desc: {
    fontSize: 12,
    lineHeight: 17,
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
  actions: {
    flexDirection: 'row',
    gap: 8,
  },
  primaryBtn: {
    flex: 1,
    paddingVertical: 9,
    paddingHorizontal: 12,
    borderRadius: 9,
    alignItems: 'center',
    justifyContent: 'center',
  },
  primaryBtnText: {
    fontSize: 12.5,
    fontWeight: '700',
  },
  primaryBtnWhite: {
    color: '#ffffff',
    fontSize: 12.5,
    fontWeight: '700',
  },
  secondaryBtn: {
    paddingVertical: 9,
    paddingHorizontal: 12,
    borderRadius: 9,
    borderWidth: 1,
    alignItems: 'center',
    justifyContent: 'center',
  },
  secondaryBtnText: {
    fontSize: 12.5,
    fontWeight: '600',
  },
});
