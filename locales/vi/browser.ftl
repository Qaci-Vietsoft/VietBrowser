### Giao diện trình duyệt: thương hiệu, thanh thẻ, nút điều hướng, thanh địa chỉ,
### chỉ báo bảo mật và thông tin trang web, chỉ báo quyền, trình đơn, thông báo
### hiển thị trên trang và hộp thoại của trình duyệt.

## Thương hiệu

-brand-name = VietBrowser
# Tên ứng dụng: tiêu đề cửa sổ và tên truy cập của vùng chính.
app-name = { -brand-name }

## Vùng cửa sổ (vùng chuyển tiêu điểm bằng F6)

chrome-toolbar =
    .aria-label = Thanh công cụ của trình duyệt
content-area =
    .aria-label = Nội dung trang web

## Thanh thẻ

tab-strip =
    .aria-label = Các thẻ
tab-new = Thẻ mới
tab-close = Đóng thẻ
# $title (String) - tiêu đề của thẻ cần đóng.
tab-close-named =
    .aria-label = Đóng { $title }
tab-untitled = Không có tiêu đề
tab-loading = Đang tải…
tab-crashed = Thẻ này đã ngừng hoạt động
tab-unresponsive = Thẻ này không phản hồi
# $count (Number) - số thẻ đang mở. Tiếng Việt không chia số nhiều.
tab-count = { $count } thẻ
tab-reopen-closed = Mở lại thẻ đã đóng
# Đọc cho trình đọc màn hình sau khi sắp xếp lại bằng bàn phím.
# $position (Number) - vị trí mới; $total (Number) - tổng số thẻ.
tab-moved = Đã chuyển thẻ đến vị trí { $position } trên { $total }

## Nút điều hướng

nav-back = Quay lại
nav-forward = Tiến tới
nav-reload = Tải lại
nav-stop = Dừng tải
nav-home = Trang chủ

## Thanh địa chỉ

omnibox =
    .aria-label = Thanh địa chỉ và tìm kiếm
    .placeholder = Tìm kiếm hoặc nhập địa chỉ
omnibox-suggestions =
    .aria-label = Gợi ý
# $engine (String) - tên công cụ tìm kiếm mặc định.
omnibox-search-with = Tìm kiếm bằng { $engine }
omnibox-suggestion-history = Từ lịch sử
omnibox-suggestion-url = Đi tới địa chỉ
omnibox-remove-suggestion = Xóa khỏi lịch sử

## Công cụ tìm kiếm (tên riêng, giữ nguyên trong cả hai danh mục)

search-engine-google = Google
search-engine-bing = Bing
search-engine-coccoc = Cốc Cốc
search-engine-custom = công cụ tìm kiếm tùy chỉnh

## Chỉ báo bảo mật và thông tin trang web

security-indicator =
    .aria-label = Xem thông tin trang web
# $state (String) - tên trạng thái bảo mật hiện tại, ví dụ “Bảo mật”.
security-indicator-named =
    .aria-label = { $state }. Xem thông tin trang web
security-neutral = Thông tin trang web
    .description = { -brand-name } chưa có thông tin về bảo mật của trang này.
security-secure = Bảo mật
    .description = Kết nối của bạn tới trang web này được bảo mật.
security-not-secure = Không bảo mật
    .description = Kết nối của bạn tới trang web này không được bảo mật. Đừng nhập thông tin nhạy cảm như mật khẩu hoặc số thẻ trên trang này.
security-broken-https = Không bảo mật
    .description = Trang web này dùng HTTPS nhưng kết nối có vấn đề, ví dụ như chứng chỉ không hợp lệ hoặc nội dung không an toàn.
security-internal = Trang của { -brand-name }
    .description = Đây là trang được tích hợp sẵn trong { -brand-name }.
security-local-file = Tệp
    .description = Bạn đang xem một tệp cục bộ hoặc tệp được chia sẻ.
cert-details-title = Chứng chỉ
cert-subject = Cấp cho
cert-issuer = Cấp bởi
cert-valid-from = Có hiệu lực từ
cert-valid-until = Có hiệu lực đến
cert-fingerprint = Dấu vân tay SHA-256
cert-details-unavailable = Không có thông tin chi tiết về chứng chỉ của trang này.

## Chỉ báo quyền

# $origin (String) - nguồn có yêu cầu cấp quyền bị chặn.
permission-blocked-indicator =
    .aria-label = Các quyền đã bị chặn đối với { $origin }
permission-blocked-title = Đã chặn trên trang web này
# $permissions (String) - danh sách tên các quyền bị chặn, ngăn cách bằng dấu phẩy.
permission-blocked-summary = Đã chặn: { $permissions }
# $origin (String) - nguồn được nhúng; $embedder (String) - nguồn cấp cao nhất.
permission-blocked-embedded = { $origin } được nhúng trong { $embedder }

## Trình đơn

menu =
    .aria-label = Trình đơn
menu-new-tab = Thẻ mới
menu-new-window = Cửa sổ mới
menu-reopen-closed-tab = Mở lại thẻ đã đóng
menu-history = Lịch sử
menu-settings = Cài đặt
menu-fullscreen = Toàn màn hình
menu-about = Giới thiệu về { -brand-name }
menu-exit = Thoát

## Toàn màn hình, cửa sổ bật lên và tệp tải xuống

# $origin (String) - nguồn của trang; $key (String) - phím để thoát toàn màn hình.
fullscreen-notice = { $origin } đang hiển thị toàn màn hình. Nhấn { $key } để thoát.
fullscreen-exit = Thoát chế độ toàn màn hình
# Tên phím Escape trong thông báo toàn màn hình.
fullscreen-key-escape = Esc
popup-blocked = Đã chặn cửa sổ bật lên
    .description = Trang web này đã cố mở một cửa sổ bật lên.
# $file (String) - tên tệp đã tải xuống.
download-saved = Đã lưu { $file } vào thư mục Tải xuống.

## Hộp thoại của trình duyệt

# $origin (String) - nguồn của trang đã mở hộp thoại.
dialog-origin-says = { $origin } cho biết
dialog-ok = OK
dialog-cancel = Hủy
dialog-prompt-input =
    .aria-label = Câu trả lời của bạn
dialog-leave-page-title = Rời khỏi trang này?
dialog-leave-page-body = Những thay đổi bạn đã thực hiện có thể sẽ không được lưu.
dialog-leave = Rời khỏi
dialog-stay = Ở lại
