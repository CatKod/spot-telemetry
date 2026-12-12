import { createContext, useCallback, useContext, useMemo, useState, type ReactNode } from 'react';
import { useColorScheme } from 'react-native';

export type ThemeMode = 'light' | 'dark';

export interface ThemePalette {
  mode: ThemeMode;
  canvas: string;
  surface: string;
  subtle: string;
  muted: string;
  aisle: string;
  borderSubtle: string;
  borderStrong: string;
  inkPrimary: string;
  inkSecondary: string;
  inkMuted: string;
  inkInverse: string;
  accent: string;
  accentSoft: string;
  accentBorder: string;
  freeInk: string;
  freeDot: string;
  freeBg: string;
  freeBorder: string;
  occInk: string;
  occDot: string;
  occBg: string;
  occBorder: string;
  warnInk: string;
  warnDot: string;
  warnBg: string;
  warnBorder: string;
  infoInk: string;
  infoBg: string;
  infoBorder: string;
  plateBg: string;
  plateBorder: string;
  plateInk: string;
}

const LIGHT_PALETTE: ThemePalette = {
  mode: 'light',
  canvas: '#f3f5f8',
  surface: '#ffffff',
  subtle: '#f8fafc',
  muted: '#eef2f6',
  aisle: '#e8edf3',
  borderSubtle: '#e2e8f0',
  borderStrong: '#cbd5e1',
  inkPrimary: '#0b1220',
  inkSecondary: '#475569',
  inkMuted: '#64748b',
  inkInverse: '#ffffff',
  accent: '#0f766e',
  accentSoft: '#e6f6f4',
  accentBorder: '#99e2d8',
  freeInk: '#15803d',
  freeDot: '#16a34a',
  freeBg: '#ecfdf5',
  freeBorder: '#a7f3d0',
  occInk: '#b91c1c',
  occDot: '#dc2626',
  occBg: '#fef2f2',
  occBorder: '#fecaca',
  warnInk: '#b45309',
  warnDot: '#d97706',
  warnBg: '#fffbeb',
  warnBorder: '#fde68a',
  infoInk: '#0369a1',
  infoBg: '#f0f9ff',
  infoBorder: '#bae6fd',
  plateBg: '#f8fafc',
  plateBorder: '#1e293b',
  plateInk: '#0f172a',
};

const DARK_PALETTE: ThemePalette = {
  mode: 'dark',
  canvas: '#090d16',
  surface: '#111827',
  subtle: '#162032',
  muted: '#1e293b',
  aisle: '#0c1322',
  borderSubtle: '#1f2b40',
  borderStrong: '#31425f',
  inkPrimary: '#f1f5f9',
  inkSecondary: '#94a3b8',
  inkMuted: '#64748b',
  inkInverse: '#090d16',
  accent: '#2dd4bf',
  accentSoft: 'rgba(45, 212, 191, 0.14)',
  accentBorder: 'rgba(45, 212, 191, 0.34)',
  freeInk: '#4ade80',
  freeDot: '#22c55e',
  freeBg: 'rgba(34, 197, 94, 0.13)',
  freeBorder: 'rgba(34, 197, 94, 0.34)',
  occInk: '#f87171',
  occDot: '#ef4444',
  occBg: 'rgba(239, 68, 68, 0.14)',
  occBorder: 'rgba(239, 68, 68, 0.34)',
  warnInk: '#fbbf24',
  warnDot: '#f59e0b',
  warnBg: 'rgba(245, 158, 11, 0.14)',
  warnBorder: 'rgba(245, 158, 11, 0.34)',
  infoInk: '#38bdf8',
  infoBg: 'rgba(56, 189, 248, 0.14)',
  infoBorder: 'rgba(56, 189, 248, 0.32)',
  plateBg: '#0f172a',
  plateBorder: '#475569',
  plateInk: '#f8fafc',
};

interface ThemeContextValue {
  mode: ThemeMode;
  colors: ThemePalette;
  setMode: (next: ThemeMode) => void;
  toggleMode: () => void;
}

const ThemeContext = createContext<ThemeContextValue>({
  mode: 'light',
  colors: LIGHT_PALETTE,
  setMode: () => {},
  toggleMode: () => {},
});

export function ThemeProvider({ children }: { children: ReactNode }) {
  const systemScheme = useColorScheme();
  const [mode, setModeState] = useState<ThemeMode>(systemScheme === 'dark' ? 'dark' : 'light');

  const setMode = useCallback((next: ThemeMode) => {
    setModeState(next);
  }, []);

  const toggleMode = useCallback(() => {
    setModeState((prev) => (prev === 'dark' ? 'light' : 'dark'));
  }, []);

  const value = useMemo<ThemeContextValue>(
    () => ({
      mode,
      colors: mode === 'dark' ? DARK_PALETTE : LIGHT_PALETTE,
      setMode,
      toggleMode,
    }),
    [mode, setMode, toggleMode],
  );

  return <ThemeContext.Provider value={value}>{children}</ThemeContext.Provider>;
}

export function useAppTheme(): ThemeContextValue {
  return useContext(ThemeContext);
}
