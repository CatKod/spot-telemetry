import { useCallback, useEffect, useMemo, useState } from 'react';
import { listRfidCards } from '../lib/data.ts';

type RfidCard = Awaited<ReturnType<typeof listRfidCards>>[number];
type CardFilter = 'ALL' | 'ACTIVE' | 'INACTIVE' | 'MASTER';

export interface RfidCardsProps {
  refreshSignal: number;
}

export function RfidCards({ refreshSignal }: RfidCardsProps) {
  const [cards, setCards] = useState<RfidCard[]>([]);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState<string | null>(null);
  const [filter, setFilter] = useState<CardFilter>('ALL');
  const [query, setQuery] = useState('');

  const fetchCards = useCallback(async () => {
    setLoading(true);
    setError(null);
    try {
      const data = await listRfidCards();
      setCards(data);
    } catch (err) {
      const detail = err instanceof Error ? err.message : 'Lỗi không xác định.';
      setError(`Không thể tải danh sách thẻ RFID: ${detail}`);
    } finally {
      setLoading(false);
    }
  }, []);

  useEffect(() => {
    void fetchCards();
  }, [fetchCards, refreshSignal]);

  const filteredCards = useMemo(() => {
    const normalizedQuery = query.trim().toLowerCase();
    return cards.filter((card) => {
      if (filter === 'ACTIVE' && !card.is_active) {
        return false;
      }
      if (filter === 'INACTIVE' && card.is_active) {
        return false;
      }
      if (filter === 'MASTER' && !card.is_master) {
        return false;
      }
      if (!normalizedQuery) {
        return true;
      }
      const haystack = [
        card.uid,
        card.label ?? '',
        card.default_plate ?? '',
      ]
        .join(' ')
        .toLowerCase();
      return haystack.includes(normalizedQuery);
    });
  }, [cards, filter, query]);

  const activeCount = cards.filter((card) => card.is_active).length;

  return (
    <section className="panel panel--rfid" aria-labelledby="rfid-heading">
      <div className="panel-head">
        <div>
          <h2 id="rfid-heading" className="panel-title">
            Quản lý thẻ RFID
          </h2>
          <p className="panel-subtitle">
            Tra cứu thẻ đang cấp phát, biển số mặc định và quyền thẻ quản trị.
          </p>
        </div>
        <span className="status-pill status-pill--neutral tabular">
          {activeCount}/{cards.length} đang dùng
        </span>
      </div>

      <div className="rfid-toolbar">
        <input
          type="search"
          className="input"
          value={query}
          onChange={(e) => setQuery(e.target.value)}
          placeholder="Tìm theo UID, nhãn hoặc biển số..."
          aria-label="Tìm kiếm thẻ RFID"
        />

        <div className="filter-pills" role="group" aria-label="Lọc trạng thái thẻ">
          {(
            [
              ['ALL', 'Tất cả'],
              ['ACTIVE', 'Hoạt động'],
              ['INACTIVE', 'Đã khóa'],
              ['MASTER', 'Thẻ Master'],
            ] as const
          ).map(([value, label]) => (
            <button
              key={value}
              type="button"
              className={`pill-btn ${filter === value ? 'pill-btn--active' : ''}`}
              onClick={() => setFilter(value)}
            >
              {label}
            </button>
          ))}
        </div>
      </div>

      {error ? (
        <div className="notice notice--error" role="alert">
          <span>{error}</span>
          <button
            type="button"
            className="btn btn--sm btn--ghost"
            onClick={() => void fetchCards()}
          >
            Thử lại
          </button>
        </div>
      ) : null}

      {loading ? (
        <div className="loading-state">Đang tải danh sách thẻ RFID...</div>
      ) : filteredCards.length === 0 ? (
        <div className="empty-state">
          {cards.length === 0
            ? 'Chưa có thẻ RFID nào được đăng ký trong hệ thống.'
            : 'Không tìm thấy thẻ RFID phù hợp với bộ lọc hiện tại.'}
        </div>
      ) : (
        <ul className="rfid-list">
          {filteredCards.map((card) => (
            <li key={card.uid} className="rfid-row">
              <div className="rfid-main">
                <div className="rfid-title-row">
                  <strong className="rfid-uid tabular">{card.uid}</strong>
                  {card.is_master ? (
                    <span className="status-pill status-pill--occupied">Master</span>
                  ) : null}
                </div>
                <span className="rfid-label">
                  {card.label ?? 'Chưa đặt nhãn chủ thẻ'}
                </span>
              </div>

              <div className="rfid-aside">
                <span className="plate-tag tabular">
                  {card.default_plate ?? 'Không gắn biển'}
                </span>
                <span
                  className={`status-pill ${
                    card.is_active ? 'status-pill--free' : 'status-pill--danger'
                  }`}
                >
                  {card.is_active ? 'Hoạt động' : 'Đã khóa'}
                </span>
              </div>
            </li>
          ))}
        </ul>
      )}
    </section>
  );
}
