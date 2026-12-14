import { useState, type FormEvent } from 'react';
import { useSessionLookup } from '../lib/hooks.ts';
import { SessionCard } from './SessionList.tsx';

interface LookupFormProps {
  now: Date;
}

const KNOWN_ERROR_MAP: Record<string, string> = {
  'Nhap bien so hoac 4 so cuoi the RFID.': 'Vui lòng nhập biển số xe hoặc 4 ký tự cuối thẻ RFID.',
  'Bien so qua dai (toi da 16 ky tu).': 'Biển số quá dài (tối đa 16 ký tự).',
  '4 so cuoi the RFID phai la 4 ky tu hex (0-9, A-F).':
    '4 ký tự cuối thẻ RFID phải gồm đúng 4 ký tự hệ 16 (0–9, A–F).',
};

function formatLookupError(message: string): string {
  return KNOWN_ERROR_MAP[message] ?? message;
}

export function LookupForm({ now }: LookupFormProps) {
  const [plate, setPlate] = useState('');
  const [rfidSuffix, setRfidSuffix] = useState('');
  const [hasSearched, setHasSearched] = useState(false);
  const { sessions, error, searching, search, clear } = useSessionLookup();

  const handleSubmit = async (event: FormEvent<HTMLFormElement>) => {
    event.preventDefault();
    setHasSearched(true);
    await search({
      plate: plate.trim() || undefined,
      rfidSuffix: rfidSuffix.trim() || undefined,
    });
  };

  const handleClear = () => {
    setPlate('');
    setRfidSuffix('');
    setHasSearched(false);
    clear();
  };

  const handleRfidChange = (raw: string) => {
    const compact = raw.replace(/[\s:-]/g, '').toUpperCase();
    // Neu nguoi dung dan ca ma the 8 ky tu (VD: A1B2C3D4), tu dong lay 4 ky tu cuoi (C3D4)
    setRfidSuffix(compact.length > 4 ? compact.slice(-4) : compact);
  };

  const hasInput = plate.trim().length > 0 || rfidSuffix.trim().length > 0;

  return (
    <section className="panel" aria-labelledby="lookup-heading">
      <div className="panel-header">
        <h2 id="lookup-heading" className="panel-title">
          Tra cứu xe đang gửi
        </h2>
        <span className="panel-meta">Biển số hoặc 4 số cuối thẻ RFID</span>
      </div>

      <form className="lookup-form" onSubmit={handleSubmit} noValidate>
        <div className="lookup-fields">
          <div className="field-group">
            <label htmlFor="lookup-plate" className="field-label">
              Biển số xe
            </label>
            <input
              id="lookup-plate"
              name="plate"
              type="text"
              className="field-input field-input--code"
              value={plate}
              onChange={(event) => setPlate(event.target.value)}
              placeholder="VD: 51A-12345"
              maxLength={16}
              autoComplete="off"
              spellCheck={false}
            />
            <span className="field-hint">Nhập đầy đủ hoặc một phần biển số</span>
          </div>

          <div className="field-group">
            <label htmlFor="lookup-rfid" className="field-label">
              4 ký tự cuối thẻ RFID
            </label>
            <input
              id="lookup-rfid"
              name="rfidSuffix"
              type="text"
              className="field-input field-input--code"
              value={rfidSuffix}
              onChange={(event) => handleRfidChange(event.target.value)}
              placeholder="VD: 9A3F"
              maxLength={16}
              autoComplete="off"
              spellCheck={false}
            />
            <span className="field-hint">4 ký tự hex (0–9, A–F)</span>
          </div>
        </div>

        <div className="lookup-actions">
          <button type="submit" className="btn btn--primary" disabled={searching}>
            {searching ? 'Đang tra cứu…' : 'Tra cứu xe'}
          </button>

          {(hasInput || hasSearched) && (
            <button type="button" className="btn" onClick={handleClear} disabled={searching}>
              Nhập lại
            </button>
          )}
        </div>
      </form>

      {error && (
        <div className="lookup-results">
          <div className="alert alert--error" role="alert">
            <div className="alert-body">
              <p className="alert-title">Không thể tra cứu</p>
              <p className="alert-text">{formatLookupError(error)}</p>
            </div>
          </div>
        </div>
      )}

      {hasSearched && !searching && !error && (
        <div className="lookup-results" aria-live="polite">
          {sessions.length === 0 ? (
            <p className="empty-state">
              Không tìm thấy xe đang gửi khớp với thông tin đã nhập. Vui lòng kiểm tra lại biển số
              hoặc 4 ký tự cuối thẻ RFID.
            </p>
          ) : (
            <>
              <p className="lookup-results-heading">
                Tìm thấy {sessions.length} phiên đang gửi phù hợp
              </p>
              <ul className="session-list">
                {sessions.map((session) => (
                  <li key={session.id}>
                    <SessionCard session={session} now={now} />
                  </li>
                ))}
              </ul>
            </>
          )}
        </div>
      )}
    </section>
  );
}

export default LookupForm;
