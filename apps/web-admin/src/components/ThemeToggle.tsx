import type { ThemeMode } from '../lib/theme.ts';

interface ThemeToggleProps {
  theme: ThemeMode;
  onChange: (next: ThemeMode) => void;
}

function SunIcon() {
  return (
    <svg width="14" height="14" viewBox="0 0 24 24" fill="none" aria-hidden="true">
      <circle cx="12" cy="12" r="4.5" stroke="currentColor" strokeWidth="2" />
      <path
        d="M12 2.5V5M12 19V21.5M4.93 4.93L6.7 6.7M17.3 17.3L19.07 19.07M2.5 12H5M19 12H21.5M4.93 19.07L6.7 17.3M17.3 6.7L19.07 4.93"
        stroke="currentColor"
        strokeWidth="2"
        strokeLinecap="round"
      />
    </svg>
  );
}

function MoonIcon() {
  return (
    <svg width="14" height="14" viewBox="0 0 24 24" fill="none" aria-hidden="true">
      <path
        d="M20.5 14.5A8.5 8.5 0 0 1 9.5 3.5a8.5 8.5 0 1 0 11 11Z"
        stroke="currentColor"
        strokeWidth="2"
        strokeLinecap="round"
        strokeLinejoin="round"
      />
    </svg>
  );
}

export function ThemeToggle({ theme, onChange }: ThemeToggleProps) {
  return (
    <div className="theme-toggle" role="radiogroup" aria-label="Chọn giao diện sáng hoặc tối">
      <button
        type="button"
        role="radio"
        aria-checked={theme === 'light'}
        className={`theme-toggle-btn ${theme === 'light' ? 'is-active' : ''}`}
        onClick={() => onChange('light')}
        title="Chuyển sang giao diện Sáng"
      >
        <SunIcon />
        <span>Sáng</span>
      </button>
      <button
        type="button"
        role="radio"
        aria-checked={theme === 'dark'}
        className={`theme-toggle-btn ${theme === 'dark' ? 'is-active' : ''}`}
        onClick={() => onChange('dark')}
        title="Chuyển sang giao diện Tối"
      >
        <MoonIcon />
        <span>Tối</span>
      </button>
    </div>
  );
}
