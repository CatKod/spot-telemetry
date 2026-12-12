/**
 * Pure version / GitHub Release tag comparison & asset selection helpers.
 * Kept platform-agnostic so it can be unit-tested directly with Node.
 */

export interface GitHubReleaseAsset {
  name: string;
  browser_download_url: string;
  size?: number;
}

export interface GitHubRelease {
  tag_name: string;
  name?: string | null;
  body?: string | null;
  html_url: string;
  draft?: boolean;
  prerelease?: boolean;
  published_at?: string | null;
  assets?: GitHubReleaseAsset[];
}

export interface ParsedVersion {
  major: number;
  minor: number;
  patch: number;
  build: number;
}

const VERSION_REGEX = /(\d+)\.(\d+)\.(\d+)(?:[-+.](\d+))?/;

export function parseReleaseVersion(tagOrVersion: string): ParsedVersion | null {
  const match = VERSION_REGEX.exec(tagOrVersion.trim());
  if (!match) return null;
  return {
    major: Number.parseInt(match[1], 10),
    minor: Number.parseInt(match[2], 10),
    patch: Number.parseInt(match[3], 10),
    build: match[4] ? Number.parseInt(match[4], 10) : 0,
  };
}

/**
 * Returns true if `candidateTag` is strictly newer than `currentTag`.
 * Supports tags like `mobile-v0.1.0-12`, `v0.2.0`, `0.1.0`.
 */
export function isNewerRelease(currentTag: string, candidateTag: string): boolean {
  const curClean = currentTag.trim();
  const candClean = candidateTag.trim();
  if (!candClean || curClean === candClean) return false;

  const cur = parseReleaseVersion(curClean);
  const cand = parseReleaseVersion(candClean);

  if (!cur || !cand) {
    // Fallback: if tag strings differ and cannot be parsed, treat candidate as newer.
    return curClean !== candClean;
  }

  if (cand.major !== cur.major) return cand.major > cur.major;
  if (cand.minor !== cur.minor) return cand.minor > cur.minor;
  if (cand.patch !== cur.patch) return cand.patch > cur.patch;
  return cand.build > cur.build;
}

export type TargetPlatform = 'android' | 'ios' | 'web';

export function pickReleaseAsset(
  release: GitHubRelease,
  platform: TargetPlatform,
): GitHubReleaseAsset | null {
  const assets = release.assets ?? [];
  if (platform === 'android') {
    return (
      assets.find((a) => a.name.toLowerCase().endsWith('.apk')) ?? null
    );
  }
  if (platform === 'ios') {
    return (
      assets.find((a) => a.name.toLowerCase().endsWith('.ipa')) ?? null
    );
  }
  return null;
}

/**
 * Picks the newest non-draft release from GitHub Releases list that is relevant
 * to the mobile app (either has a platform asset or has a `mobile-` / semver tag).
 */
export function selectLatestMobileRelease(
  releases: GitHubRelease[],
  platform: TargetPlatform,
): GitHubRelease | null {
  const valid = releases.filter((r) => !r.draft && Boolean(r.tag_name));
  if (valid.length === 0) return null;

  // Prefer the newest release that actually carries a matching platform binary.
  if (platform === 'android' || platform === 'ios') {
    const withBinary = valid.find((r) => pickReleaseAsset(r, platform) !== null);
    if (withBinary) return withBinary;
  }

  // Fallback to newest mobile-tagged or semver release.
  return (
    valid.find((r) => r.tag_name.toLowerCase().includes('mobile')) ??
    valid.find((r) => parseReleaseVersion(r.tag_name) !== null) ??
    valid[0]
  );
}
