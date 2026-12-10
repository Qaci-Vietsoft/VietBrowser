# Badge

Chip trạng thái hình viên thuốc, một hai chữ, đặt cạnh tên (đơn hàng, phiên bản, app chờ duyệt).

- `.badge.ok` / `.warn` / `.error` (`.danger`) / `.info` (`.brand`); không lớp là trung tính.
- Ba trạng thái ok, warn, error có chấm tròn `currentColor` phía trước, nên không chỉ phân biệt bằng màu.
- Màu cặp: `vs-ok-bg`/`vs-ok-fg`, `vs-wait-bg`/`vs-wait-fg`, `vs-bad-bg`/`vs-bad-fg`, `vs-info-bg`/`vs-info-fg` (đều ≥ 6:1 ở cả hai chế độ).
- Badge có `margin-left:8px` để đứng sau chữ; đầu dòng thì đặt `margin-left:0`.
- Màu chỉ để báo trạng thái, không trang trí.
