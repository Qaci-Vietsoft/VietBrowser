# Button

Nút bấm cao 48px, bo `r-sm`, chữ `label` (700, .95rem); mặc định nền `vs-primary-strong`, chữ `vs-on-primary`.

- **Biến thể** (lớp trên `button`, `.btn`, `a.button`): mặc định (chính), `.cta` (hành động của trang: Cài, Mua, Tìm), `.secondary` (nền `vs-muted`), `.ghost` (trong suốt), `.danger` (nền `vs-danger`, chữ trắng), `.danger-outline`.
- Mỗi màn hình **một** `.cta`. Động từ đứng đầu, viết như câu: "Cài đặt", "Gửi lại mã".
- `button` trần chiếm hết chiều ngang và có `margin-top:18px` (nút cuối form). Đặt trong `.actions`, `.head-actions`, `form.inline` hay ô bảng thì nút co về độ rộng chữ.
- Hover: nhấc 1px, nền chuyển `vs-heading` (tối: `vs-primary`). `:disabled` mờ 50%.
- Focus: `outline 3px vs-ring`, cách 3px. Không bỏ outline.
- Nút icon trên thanh trên cùng là `.hbtn` (44×44), có `.sr` cho tên đọc màn hình.
