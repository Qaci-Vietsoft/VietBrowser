# VietSoft — design system

VietSoft là cửa hàng phần mềm Việt Nam chạy trên nền tảng F-EcoSystem-Software. Giao diện trung tính, giống một kho ứng dụng: nền xám rất nhạt, thẻ trắng, một màu nhấn chàm lấy từ logo. Hai điều cần nổi lên là **phần mềm tự chủ của Việt Nam** và **bảo mật: mọi bản cài đều được kiểm trước**. Màu Việt Nam (đỏ cờ, vàng sao) chỉ dùng điểm xuyết.

Hệ thống này lấy từ mã đang chạy: `services/feco-server/templates/base.html` (nhánh `dev`, commit `a28296b`, 09/12/2026). Tên token và lớp CSS giữ nguyên như trong mã, nên chép sang template Askama dùng được ngay.

## Giọng văn

- Tiếng Việt là ngôn ngữ chính; có bản tiếng Anh, tiếng Pháp, tiếng Nhật qua i18n. Ngôn ngữ mặc định lấy theo `Accept-Language`.
- Câu ngắn, nói thẳng, xưng "bạn". Viết như câu thường, không viết hoa mọi chữ: "Cài đặt", "Gửi lại mã".
- Nút bắt đầu bằng động từ. Thông báo nói chuyện gì xảy ra rồi bảo cần làm gì: "Không kết nối được cổng thanh toán. Thử lại".
- Không cường điệu, không emoji, không dấu chấm than.
- **Chỉ nói điều đã được xác nhận.** Không viết nơi lưu dữ liệu hay đội ngũ khi chưa có xác nhận (QUESTIONS.md mục 141). Số liệu bảo mật (ký 100%, quét lại sau 7 ngày, thu hồi trong 1 giờ) phải khớp với những gì hệ thống thật sự làm.
- Tên sản phẩm: V-Eco, V-Launcher, V-Builder, V-Coin, "Store". Tên kỹ thuật (crate, lệnh, cookie) vẫn là `f`/`feco`.
- Số dùng dấu chấm ngăn nghìn: 1.248 V-Coin.

## Màu

Mỗi token màu có hai chế độ, **Sáng** và **Tối**. Trong mã, chế độ do `data-theme` trên `<html>` quyết định (`light`, `dark`, `system`); người dùng đổi bằng nút mặt trăng/mặt trời.

- **Nền**: `vs-bg` cho trang, `vs-card` cho thẻ. Viền 1px `vs-border`. Không dùng gradient, không đổ bóng ngoài `vs-shadow`.
- **Chữ**: `vs-heading` cho tiêu đề, `vs-fg` cho chữ thân, `vs-muted-fg` cho chữ phụ. Cả ba đều ≥ 5,29:1 trên mọi nền ở cả hai chế độ.
- **Nhấn**: `vs-primary-strong` (chàm #4338CA) cho nút chính, link, mục đang chọn. Ở chế độ tối nó chỉ đạt 3,36:1 trên thẻ, nên link chuyển sang `vs-secondary` và mục đang chọn chuyển sang `vs-heading`.
- **Trạng thái**: các cặp `vs-ok-*`, `vs-wait-*`, `vs-bad-*`, `vs-info-*` (nền + chữ, đều ≥ 6:1). Badge thêm chấm tròn để không chỉ dựa vào màu.
- **Việt Nam**: `vs-vn-red`, `vs-vn-gold`, chỉ dùng cho cờ nhỏ trong Kicker và hoạ tiết mặt trống. Không làm nền nút, không làm chữ.
- Các token `vs-sun`, `vs-violet`, `vs-pink`, `vs-indigo`, `vs-on-sun`, `vs-on-green` còn lại từ template flat cũ (nhiều màu), được giữ để không vỡ mã. Không dùng cho giao diện mới.

## Chữ

- **Be Vietnam Pro** (SIL OFL 1.1), độ đậm 400, 500, 700, 800, đủ dấu tiếng Việt. Tự phục vụ ở `/fonts`, không gọi Google Fonts (vì CSP và quyền riêng tư). Tệp tách ba tập con theo `unicode-range`: `vietnamese`, `latin-ext`, `latin`.
- Mono là JetBrains Mono nếu máy có, nếu không thì `ui-monospace`/Consolas. Hiện chưa tự phục vụ tệp JetBrains Mono.
- Tiêu đề giãn chữ âm (−0,02 đến −0,035em) và `text-wrap: balance`. Các cỡ h1, display, page-title co giãn bằng `clamp()`; bảng Chữ ghi cỡ lớn nhất.
- Tag và nhãn kỹ thuật dùng mono viết hoa, giãn .08em.
- `html` có `font-size: calc(16px * var(--scale, 1))`: người dùng chọn cỡ chữ ở trang Giao diện, mọi `rem` co giãn theo.

## Khoảng cách, bo góc, bố cục

- `pad` 32px (đệm thẻ) và `gap` 16px (khoảng giữa khối). Chế độ gọn (`data-density=compact`) đổi thành `pad-compact` 20px, `gap-compact` 10px.
- Bo góc: `r-sm` 8px (nút, ô nhập), `r` 12px, `r-lg` 20px (thẻ, bảng), `r-xl` 28px, `r-pill` cho badge và chip.
- `main` rộng tối đa 640px cho form; `main.wide` 1216px cho Store; khu quản trị 1280px, cột trái 260px.
- Vùng bấm tối thiểu 44px; nút và ô nhập cao 48px.

## Chuyển động

- `dur-fast` 150ms, `dur` 220ms, `dur-slow` 400ms; đường cong `ease` và `ease-back` (nảy nhẹ).
- Hover chỉ nhấc 1–4px và đổi viền. Hero có hiệu ứng hiện dần một lần khi mở trang.
- `prefers-reduced-motion: reduce` tắt mọi transition và animation.

## Icon

- Nét 2px, đầu tròn, khung 24×24, màu `currentColor` (kiểu Lucide, giấy phép ISC). Trong mã là sprite `<symbol>`: `h-*` ở `base.html` (thanh trên cùng) và `i-*` ở `home.html`. Nhóm **Icons** chứa từng icon tách ra, tô sẵn #1D1D1F để xem; khi dùng thật thì để `currentColor`.
- Nút chỉ có icon phải có `title` và chữ `.sr` cho trình đọc màn hình.
- **Logo cổng thanh toán (VNPAY, ZaloPay, Visa, VietQR) chỉ ghi bằng chữ** cho tới khi xác nhận được quy định thương hiệu của từng cổng. Không dùng tên, logo của ArtCraft, Craft Anything hay sản phẩm thương mại khác.

## Logo

- **VietSoft mark**: ô vuông bo 16/64 màu chàm #4F46E5, dấu tích chữ V trắng và vàng #FBBF24. Đứng cạnh chữ "VietSoft" (700, 1.375rem) trên thanh trên cùng; cỡ 36px. Màu cố định, không đổi theo chế độ.
- **Apps**: logo 8 app Việt sắp ra mắt (VietBrowser, VietCalendar, VietCell, VietMail, VietNotion, VietPDF, VietSlide, VietWord), mỗi logo một màu riêng. Màu đó cũng là `--tint` của thẻ app.

## Component

Giao diện web là HTML do máy chủ dựng (Askama), không phải React. Mỗi component ở đây là **lớp CSS** trong `components/bundle.css` (chép nguyên từ `base.html`) cùng một bản xem trước HTML tĩnh dùng đúng markup của template. Muốn dùng: nạp `tokens.css` và `bundle.css`, rồi viết markup như bản xem trước.

Các nhóm: Hành động (Button), Trạng thái (Badge, Tag), Điều hướng (Topbar, Chip, Breadcrumbs), Biểu mẫu (TextField), Phản hồi (Message), Bố cục (Card), Dữ liệu (Table, Stat), Store (AppCard, Kicker, Trustbar).

## Khả năng tiếp cận

- Focus bàn phím: outline 3px `vs-ring`, cách 3px. Không ẩn outline.
- Chữ ≥ 4,5:1 ở cả hai chế độ (đã kiểm các cặp chính). Hai cặp lấy từ mã còn yếu, ghi trong ghi chú token: `vs-primary-strong` trên thẻ tối (3,36:1) và viền ô nhập `vs-border` (1,32:1, dưới 3:1).
- Lỗi ô nhập nối bằng `aria-describedby`; mục đang chọn dùng `aria-current`.

## Phần chưa đồng bộ

- Từ `base.html` chưa đưa thành card riêng: thanh chân trang, khu quản trị (`.admin-shell`, hàng chờ duyệt `.rq-*`, thanh lọc `.list-tools`), danh sách app nhà phát triển (`.app-row`), tin nhắn (`.chat-*`), timeline, chọn ô (`.tile`), biểu đồ cột (`.bars`), hero và các khối trang chủ (`.soon`, `.up-*`, `.eco`, `.vn`, `.step`), trang chi tiết app (`.pd-*`, `.dl-*`, `.buy`), tài liệu (`.docs`). CSS của chúng đã có trong `bundle.css`.
- `docs/design/template/design-system/vietsoft/` (MASTER.md, tokens.css/json, 30/11) là bộ màu sặc sỡ cũ, không còn khớp với giao diện; hệ thống này thay cho nó.
- V-Launcher (Slint) và ứng dụng di động chưa đọc token từ đây.
