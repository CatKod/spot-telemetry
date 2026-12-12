import type { ConfigContext, ExpoConfig } from 'expo/config';

export default ({ config }: ConfigContext): ExpoConfig => ({
  ...config,
  name: 'Spot Telemetry',
  slug: 'spot-telemetry-mobile',
  version: '0.1.0',
  orientation: 'portrait',
  scheme: 'spot-telemetry',
  userInterfaceStyle: 'automatic',
  ios: {
    supportsTablet: true,
    bundleIdentifier: 'vn.spot.telemetry',
  },
  android: {
    package: 'vn.spot.telemetry',
    permissions: ['android.permission.REQUEST_INSTALL_PACKAGES'],
  },
  web: {
    bundler: 'metro',
    output: 'static',
  },
  plugins: ['expo-router', 'expo-status-bar'],
  experiments: {
    typedRoutes: true,
  },
});
