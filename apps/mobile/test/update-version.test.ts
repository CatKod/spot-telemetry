import test from 'node:test';
import assert from 'node:assert/strict';
import {
  isNewerRelease,
  parseReleaseVersion,
  pickReleaseAsset,
  selectLatestMobileRelease,
  type GitHubRelease,
} from '../src/lib/update-version.ts';

test('parseReleaseVersion parses standard and CI mobile tags', () => {
  assert.deepEqual(parseReleaseVersion('0.1.0'), { major: 0, minor: 1, patch: 0, build: 0 });
  assert.deepEqual(parseReleaseVersion('mobile-v0.1.0-12'), {
    major: 0,
    minor: 1,
    patch: 0,
    build: 12,
  });
  assert.deepEqual(parseReleaseVersion('v1.2.3-45'), {
    major: 1,
    minor: 2,
    patch: 3,
    build: 45,
  });
});

test('isNewerRelease compares build numbers and semver correctly', () => {
  assert.equal(isNewerRelease('0.1.0', 'mobile-v0.1.0-1'), true);
  assert.equal(isNewerRelease('mobile-v0.1.0-11', 'mobile-v0.1.0-12'), true);
  assert.equal(isNewerRelease('mobile-v0.1.0-12', 'mobile-v0.1.0-12'), false);
  assert.equal(isNewerRelease('mobile-v0.1.0-12', 'mobile-v0.1.0-11'), false);
  assert.equal(isNewerRelease('mobile-v0.1.0-99', 'mobile-v0.2.0-1'), true);
});

test('selectLatestMobileRelease ignores drafts and picks platform binary', () => {
  const releases: GitHubRelease[] = [
    {
      tag_name: 'mobile-v0.1.0-20',
      html_url: 'https://github.com/CatKod/spot-telemetry/releases/tag/mobile-v0.1.0-20',
      draft: true,
      assets: [{ name: 'spot-telemetry-android.apk', browser_download_url: 'https://example/draft.apk' }],
    },
    {
      tag_name: 'firmware-v1.0.0',
      html_url: 'https://github.com/CatKod/spot-telemetry/releases/tag/firmware-v1.0.0',
      draft: false,
      assets: [{ name: 'stm32.bin', browser_download_url: 'https://example/stm32.bin' }],
    },
    {
      tag_name: 'mobile-v0.1.0-19',
      html_url: 'https://github.com/CatKod/spot-telemetry/releases/tag/mobile-v0.1.0-19',
      draft: false,
      prerelease: true,
      assets: [
        { name: 'spot-telemetry-android.apk', browser_download_url: 'https://example/app.apk' },
        { name: 'spot-telemetry-ios-unsigned.ipa', browser_download_url: 'https://example/app.ipa' },
      ],
    },
  ];

  const pickedAndroid = selectLatestMobileRelease(releases, 'android');
  assert.equal(pickedAndroid?.tag_name, 'mobile-v0.1.0-19');
  assert.equal(pickReleaseAsset(pickedAndroid!, 'android')?.name, 'spot-telemetry-android.apk');
  assert.equal(pickReleaseAsset(pickedAndroid!, 'ios')?.name, 'spot-telemetry-ios-unsigned.ipa');
});
