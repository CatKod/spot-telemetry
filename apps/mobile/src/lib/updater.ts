/**
 * Tự động kiểm tra bản cập nhật trên GitHub Releases khi mở app,
 * tự tải APK và mở trình cài đặt Android (hoặc mở trang tải cho iOS/Web).
 */

import { useCallback, useEffect, useRef, useState } from 'react';
import { Linking, Platform } from 'react-native';
import * as FileSystem from 'expo-file-system/legacy';
import * as IntentLauncher from 'expo-intent-launcher';
import {
  isNewerRelease,
  pickReleaseAsset,
  selectLatestMobileRelease,
  type GitHubRelease,
  type TargetPlatform,
} from './update-version.ts';

const DEFAULT_GITHUB_REPO = 'CatKod/spot-telemetry';
const FALLBACK_APP_VERSION = '0.1.0';

// Android Intent flags: FLAG_GRANT_READ_URI_PERMISSION (1) | FLAG_ACTIVITY_NEW_TASK (0x10000000)
const ANDROID_INSTALL_FLAGS = 1 | 268435456;

export function getGithubRepo(): string {
  const fromEnv = process.env.EXPO_PUBLIC_GITHUB_REPO?.trim();
  return fromEnv && fromEnv.includes('/') ? fromEnv : DEFAULT_GITHUB_REPO;
}

export function getCurrentBuildTag(): string {
  const fromEnv = process.env.EXPO_PUBLIC_APP_BUILD_TAG?.trim();
  return fromEnv || FALLBACK_APP_VERSION;
}

function getTargetPlatform(): TargetPlatform {
  if (Platform.OS === 'android') return 'android';
  if (Platform.OS === 'ios') return 'ios';
  return 'web';
}

export interface AvailableUpdate {
  tag: string;
  name: string;
  notes: string;
  releaseUrl: string;
  downloadUrl: string;
  assetName: string | null;
  assetSizeBytes: number | null;
  publishedAt: string | null;
}

export type UpdateStatus =
  | 'idle'
  | 'checking'
  | 'up-to-date'
  | 'available'
  | 'downloading'
  | 'ready-to-install'
  | 'error';

export interface UpdaterState {
  status: UpdateStatus;
  currentTag: string;
  update: AvailableUpdate | null;
  progress: number; // 0..100
  localApkUri: string | null;
  error: string | null;
  dismissed: boolean;
}

export async function fetchLatestGithubUpdate(): Promise<{
  currentTag: string;
  update: AvailableUpdate | null;
}> {
  const repo = getGithubRepo();
  const currentTag = getCurrentBuildTag();
  const platform = getTargetPlatform();

  const url = `https://api.github.com/repos/${repo}/releases?per_page=10`;
  const response = await fetch(url, {
    headers: {
      Accept: 'application/vnd.github+json',
      'User-Agent': 'SpotTelemetry-Mobile-Updater',
    },
  });

  if (!response.ok) {
    throw new Error(`GitHub API trả về mã lỗi ${response.status}`);
  }

  const releases = (await response.json()) as GitHubRelease[];
  if (!Array.isArray(releases)) {
    return { currentTag, update: null };
  }

  const latest = selectLatestMobileRelease(releases, platform);
  if (!latest || !isNewerRelease(currentTag, latest.tag_name)) {
    return { currentTag, update: null };
  }

  const asset = pickReleaseAsset(latest, platform);
  return {
    currentTag,
    update: {
      tag: latest.tag_name,
      name: latest.name?.trim() || latest.tag_name,
      notes: (latest.body ?? '').trim(),
      releaseUrl: latest.html_url,
      downloadUrl: asset?.browser_download_url ?? latest.html_url,
      assetName: asset?.name ?? null,
      assetSizeBytes: typeof asset?.size === 'number' ? asset.size : null,
      publishedAt: latest.published_at ?? null,
    },
  };
}

export async function launchAndroidApkInstaller(localFileUri: string): Promise<void> {
  const contentUri = await FileSystem.getContentUriAsync(localFileUri);
  await IntentLauncher.startActivityAsync('android.intent.action.VIEW', {
    data: contentUri,
    flags: ANDROID_INSTALL_FLAGS,
    type: 'application/vnd.android.package-archive',
  });
}

export interface UseGithubAutoUpdaterOptions {
  /** Tự động tải APK ngay khi phát hiện bản mới trên Android (mặc định: true). */
  autoDownloadOnAndroid?: boolean;
}

export function useGithubAutoUpdater(options: UseGithubAutoUpdaterOptions = {}) {
  const { autoDownloadOnAndroid = true } = options;
  const currentTag = getCurrentBuildTag();

  const [state, setState] = useState<UpdaterState>({
    status: 'idle',
    currentTag,
    update: null,
    progress: 0,
    localApkUri: null,
    error: null,
    dismissed: false,
  });

  const downloadInFlightRef = useRef(false);

  const installDownloadedApk = useCallback(async (fileUri: string, fallbackUrl: string) => {
    try {
      await launchAndroidApkInstaller(fileUri);
    } catch {
      // Fallback: mở link tải trực tiếp bằng trình duyệt nếu thiết bị chặn intent cài đặt.
      await Linking.openURL(fallbackUrl);
    }
  }, []);

  const downloadAndInstall = useCallback(
    async (target: AvailableUpdate) => {
      if (Platform.OS !== 'android' || !target.assetName?.toLowerCase().endsWith('.apk')) {
        await Linking.openURL(target.downloadUrl);
        return;
      }

      if (downloadInFlightRef.current) return;
      downloadInFlightRef.current = true;

      setState((prev) => ({
        ...prev,
        status: 'downloading',
        progress: 0,
        error: null,
        dismissed: false,
      }));

      try {
        const cacheDir = FileSystem.cacheDirectory ?? FileSystem.documentDirectory;
        if (!cacheDir) {
          throw new Error('Không truy cập được thư mục bộ nhớ đệm để tải APK.');
        }

        const safeTag = target.tag.replace(/[^a-zA-Z0-9._-]/g, '_');
        const destUri = `${cacheDir}spot-telemetry-${safeTag}.apk`;

        const downloadResumable = FileSystem.createDownloadResumable(
          target.downloadUrl,
          destUri,
          {},
          (progressEvent) => {
            const total = progressEvent.totalBytesExpectedToWrite;
            if (total > 0) {
              const pct = Math.min(
                100,
                Math.max(0, Math.round((progressEvent.totalBytesWritten / total) * 100)),
              );
              setState((prev) => ({ ...prev, progress: pct }));
            }
          },
        );

        const result = await downloadResumable.downloadAsync();
        if (!result || !result.uri) {
          throw new Error('Quá trình tải file APK bị gián đoạn.');
        }

        setState((prev) => ({
          ...prev,
          status: 'ready-to-install',
          progress: 100,
          localApkUri: result.uri,
        }));

        await installDownloadedApk(result.uri, target.downloadUrl);
      } catch (err) {
        const message =
          err instanceof Error ? err.message : 'Không thể tải bản cập nhật từ GitHub.';
        setState((prev) => ({
          ...prev,
          status: 'error',
          error: message,
        }));
      } finally {
        downloadInFlightRef.current = false;
      }
    },
    [installDownloadedApk],
  );

  const checkForUpdates = useCallback(
    async (opts?: { manual?: boolean }) => {
      const isManual = Boolean(opts?.manual);
      setState((prev) => ({
        ...prev,
        status: 'checking',
        error: null,
        dismissed: isManual ? false : prev.dismissed,
      }));

      try {
        const { update } = await fetchLatestGithubUpdate();
        if (!update) {
          setState((prev) => ({
            ...prev,
            status: 'up-to-date',
            update: null,
          }));
          return;
        }

        setState((prev) => ({
          ...prev,
          status: 'available',
          update,
          dismissed: false,
        }));

        if (
          autoDownloadOnAndroid &&
          Platform.OS === 'android' &&
          update.assetName?.toLowerCase().endsWith('.apk')
        ) {
          await downloadAndInstall(update);
        }
      } catch (err) {
        const message =
          err instanceof Error ? err.message : 'Không thể kiểm tra cập nhật trên GitHub.';
        setState((prev) => ({
          ...prev,
          status: isManual ? 'error' : 'idle',
          error: isManual ? message : null,
        }));
      }
    },
    [autoDownloadOnAndroid, downloadAndInstall],
  );

  const triggerInstallOrDownload = useCallback(async () => {
    if (!state.update) return;
    if (state.localApkUri && Platform.OS === 'android') {
      await installDownloadedApk(state.localApkUri, state.update.downloadUrl);
      return;
    }
    await downloadAndInstall(state.update);
  }, [state.update, state.localApkUri, installDownloadedApk, downloadAndInstall]);

  const dismiss = useCallback(() => {
    setState((prev) => ({ ...prev, dismissed: true }));
  }, []);

  // Tự động kiểm tra cập nhật mỗi khi mở app.
  useEffect(() => {
    void checkForUpdates({ manual: false });
  }, [checkForUpdates]);

  return {
    state,
    checkForUpdates,
    triggerInstallOrDownload,
    dismiss,
  };
}
