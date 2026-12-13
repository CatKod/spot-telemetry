/* SPDX-License-Identifier: GPL-3.0-only */
/* Single source of truth for what the model may call.
 *
 * SINH TỰ ĐỘNG từ `training/smart-parking/data/tools/parking_tools.json` bằng
 * `tools/gen_tools_schema_h.py`. Đừng sửa tay: `tools/check_schema_sync.py`
 * so byte-by-byte và fail nếu lệch.
 *
 * Schema v3 (SPEC `docs/p4-chatbot-schema-v3-SPEC.md`) — **3 tool**:
 * `count_free_slots`, `find_car`, `chat_reply`.
 *
 * Vì sao v3 khác v2 — đo được, không phải ý kiến (SPEC v3 §1):
 *
 *  - `reply(text)` bị BỎ. Nó buộc model 45M sinh câu tiếng Anh tự do. Trên
 *    test set: 0/24. Ép `<think></think>` rỗng: 0/12. Ở base model chưa
 *    fine-tune: 0. Ba cấu hình độc lập cùng 0 nghĩa là năng lực của model,
 *    không phải lỗi decode hay lượng tử hoá.
 *  - Thay bằng `chat_reply(kind)`, enum đóng 4 giá trị. Việc sinh chữ biến
 *    mất khỏi model; firmware tra bảng `const char *` rồi in.
 *
 * Vì sao VẪN thêm `description` dù nó tốn token:
 *
 *     prefix (đo được)    165   <- 624 byte như bản này
 *     câu hỏi dài nhất      14
 *     call rộng nhất        21
 *
 *     Cửa sổ 256 nên còn 77 token dư. Đo được: không có `description`,
 *     reasoning của base model kết luận "No location or map tool available"
 *     cho "where did <plate> park" - nó không nối được tên `find_car` với việc
 *     tra vị trí đỗ. `find_car` đạt 0/12 ở cấu hình đó, 9/12 khi prompt nói rõ
 *     tool làm gì.
 *
 * Bốn tính chất phải giữ, đừng đảo lại:
 *
 *  1. Compact, không khoảng trắng. Model được train trên JSON tool không
 *     whitespace; pretty-print nó đổi cách model đọc prefix.
 *
 *  2. Tên tool mang nghĩa, vì model khớp từ chứ không suy luận.
 *     `count_free_slots` gọi là `parking_status` chỉ đạt 10.7% khi
 *     `properties: {}`: với object rỗng thì cái tên là tín hiệu duy nhất.
 *
 *  3. `type` giữ trên mọi field dù trông thừa. Bỏ nó tiết kiệm 22 token và
 *     model phát ra `"plate": 2934527` — số thay vì chuỗi. Type là thứ giữ
 *     decoder trung thực.
 *
 *  4. `card` là integer với `minimum: 1000`. Biển số Việt Nam mở đầu bằng mã
 *     tỉnh hai chữ số, nên khi range mở, "look up 30H30347" decode thành
 *     `{"card": 30}`. Minimum 1000 khiến 30 không sinh được, còn lại chỉ có
 *     `plate`. Đầu đọc RFID hiện 4 chữ số vì cùng lý do.
 *
 * KHÔNG có `gate_barrier` và `slot_light` (SPEC v2 §1): mở cổng phải qua
 * RFID + đối chiếu biển số ở S3/H7, và mạch không có LED/relay theo ô đỗ.
 * Model được train để trả `[]` cho "open the gate" — đó là hành vi ĐÚNG.
 *
 * Sửa file này thì phải train lại. Model train trên schema này mà prompt bằng
 * schema khác là cách nhanh nhất để có lệnh gọi sai mà trông hợp lý.
 */
#ifndef TOOLS_SCHEMA_H
#define TOOLS_SCHEMA_H

#define TOOLS_JSON \
"[{\"name\":\"count_free_slots\",\"description\":\"Count the parking " \
"slots that are free right now.\",\"parameters\":{\"type\":\"object\"" \
",\"properties\":{},\"required\":[]}},{\"name\":\"find_car\",\"descri" \
"ption\":\"Find where a car is parked and its parking status, by plat" \
"e or card.\",\"parameters\":{\"type\":\"object\",\"properties\":{\"p" \
"late\":{\"type\":\"string\"},\"card\":{\"type\":\"integer\",\"minimu" \
"m\":1000,\"maximum\":9999}},\"required\":[]}},{\"name\":\"chat_reply" \
"\",\"description\":\"Answer a greeting, thanks, identity or help que" \
"stion.\",\"parameters\":{\"type\":\"object\",\"properties\":{\"kind" \
"\":{\"type\":\"string\",\"enum\":[\"greet\",\"help\",\"who\",\"thank" \
"s\"]}},\"required\":[\"kind\"]}}]"

/* Request bộ self-test gửi, và một lệnh gọi đúng trông thế nào. */
#define SELFTEST_QUERY "how many free slots are there"
#define SELFTEST_TOOL  "count_free_slots"

/* Request thứ hai chỉ có nghĩa sau request thứ nhất: `!convcheck` hỏi một tool
 * ở lượt follow-up, để so trả lời từ token đã nhớ với decode lại.
 *
 * Đổi từ "open the gate for 20 seconds" (SPEC v2 §5): câu đó không còn tool
 * nào nhận, nên follow-up sẽ luôn là `[]` và phép so mất ý nghĩa. */
#define CONV_FOLLOWUP "find the car with plate 30H30347"

#endif
