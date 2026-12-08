const GUIDE_STEPS = [
  {
    number: 1,
    title: 'Đưa xe vào vạch nhận diện biển số',
    description:
      'Dừng xe đúng vị trí trước thanh chắn cổng để camera chụp rõ biển số. Tránh che khuất biển số hoặc dừng quá sát thanh chắn.',
  },
  {
    number: 2,
    title: 'Quẹt thẻ RFID tại đầu đọc cổng vào',
    description:
      'Chạm thẻ RFID vào đầu đọc cho đến khi nghe tiếng bíp xác nhận. Khi bãi còn chỗ trống, hệ thống tự động lưu biển số và mở cổng.',
  },
  {
    number: 3,
    title: 'Quẹt lại đúng thẻ để đối chiếu khi ra',
    description:
      'Tại cổng ra, dừng xe để camera quét biển số rồi quẹt thẻ RFID đã dùng lúc vào. Biển số khớp cổng sẽ tự mở; nếu báo lệch biển số, vui lòng chờ quản trị viên kiểm tra.',
  },
] as const;

export function HowToUse() {
  return (
    <section className="panel" aria-labelledby="how-to-use-heading">
      <div className="panel-header">
        <h2 id="how-to-use-heading" className="panel-title">
          Hướng dẫn ra vào bãi
        </h2>
        <span className="panel-meta">3 bước tại cổng</span>
      </div>

      <ol className="steps-list">
        {GUIDE_STEPS.map((step) => (
          <li key={step.number} className="step-item">
            <span className="step-num" aria-hidden="true">
              {step.number}
            </span>
            <div>
              <h3 className="step-title">{step.title}</h3>
              <p className="step-desc">{step.description}</p>
            </div>
          </li>
        ))}
      </ol>

      <p className="guide-note">
        Mẹo: Bạn có thể nhập biển số hoặc 4 ký tự cuối thẻ RFID ở mục Tra cứu xe để theo dõi thời
        gian gửi và mức phí tạm tính trước khi ra cổng.
      </p>
    </section>
  );
}

export default HowToUse;
