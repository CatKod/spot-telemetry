import type { ConfigContext, ExpoConfig } from 'expo/config';

export default ({ config }: ConfigContext): ExpoConfig => ({
  ...config,
  name: 'Spot Telemetry',
  slug: 'spot-telemetry-mobile',
  version: '0.1.0',
  orientation: 'portrait',
  scheme: 'spot-telemetry',
  userInterfaceStyle: 'automatic',
  icon: './assets/icon.png',
  ios: {
    supportsTablet: true,
    bundleIdentifier: 'vn.spot.telemetry',
  },
  android: {
    package: 'vn.spot.telemetry',
    adaptiveIcon: {
      foregroundImage: './assets/adaptive-icon.png',
      backgroundColor: '#090d16',
    },
    permissions: ['android.permission.REQUEST_INSTALL_PACKAGES'],
  },
  web: {
    bundler: 'metro',
    output: 'static',
    favicon: './assets/favicon.png',
  },
  plugins: ['expo-router', 'expo-status-bar'],
  experiments: {
    typedRoutes: true,
  },
});
