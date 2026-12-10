# Topbar

Thanh trên cùng dính đầu trang, cao tối thiểu 76px: logo VietSoft, menu chính, công cụ (tìm, tin nhắn, thông báo, ví, ngôn ngữ, giao diện sáng/tối, tài khoản).

- Nền `vs-bg` 88% có làm mờ phía sau, viền dưới `vs-border`.
- Mục đang ở: `aria-current`, chữ `vs-primary-strong` 700 và vạch 3px dưới chân (tối: chữ `vs-heading`, vạch `vs-secondary`).
- Nút icon `.hbtn` 44×44, luôn có `.sr` hoặc `title`. Số chưa đọc là `.badge` đỏ `vs-danger` ở góc.
- Màn hẹp: menu chính gom vào `.hmenu--nav`.
- Dưới 1024px menu chính ẩn và gom vào `.hmenu--nav`; bản xem trước dựng ở 1200px để thấy menu đầy đủ.
