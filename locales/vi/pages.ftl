### Trang nội bộ: trang thẻ mới, trang lịch sử và trang cài đặt.

## Trang thẻ mới

new-tab-title = Thẻ mới
new-tab-search =
    .aria-label = Tìm kiếm trên web
    .placeholder = Tìm kiếm hoặc nhập địa chỉ
new-tab-top-sites = Trang web thường truy cập
# $title (String) - tiêu đề của trang web cần xóa.
new-tab-remove-top-site =
    .aria-label = Xóa { $title }

## Trang lịch sử

history-title = Lịch sử
history-search =
    .aria-label = Tìm kiếm trong lịch sử
    .placeholder = Tìm kiếm trong lịch sử
# Tiêu đề theo ngày; các ngày cũ hơn hiển thị ngày tháng đã định dạng.
history-today = Hôm nay
history-yesterday = Hôm qua
history-empty = Lịch sử duyệt web của bạn đang trống.
# $query (String) - nội dung tìm kiếm.
history-no-results = Không có mục lịch sử nào khớp với “{ $query }”.
history-delete-entry = Xóa khỏi lịch sử
# $title (String) - tiêu đề của mục cần xóa.
history-delete-entry-named =
    .aria-label = Xóa { $title } khỏi lịch sử
history-delete-range = Xóa lịch sử
history-range-last-hour = Giờ qua
history-range-last-day = 24 giờ qua
history-range-last-7-days = 7 ngày qua
history-range-last-4-weeks = 4 tuần qua
history-range-all-time = Từ trước đến nay
history-load-more = Hiển thị thêm

## Xóa dữ liệu duyệt web

clear-data-title = Xóa dữ liệu duyệt web
clear-data-time-range = Phạm vi thời gian
clear-data-history = Lịch sử duyệt web
clear-data-cookies = Cookie và các dữ liệu khác của trang web
clear-data-cache = Hình ảnh và tệp được lưu trong bộ nhớ đệm
clear-data-confirm = Xóa dữ liệu
clear-data-done = Đã xóa dữ liệu duyệt web.
clear-data-cancel = Hủy

## Trang cài đặt: chung

settings-title = Cài đặt
settings-search =
    .aria-label = Tìm kiếm trong cài đặt
    .placeholder = Tìm kiếm trong cài đặt
# $query (String) - nội dung tìm kiếm.
settings-no-results = Không có cài đặt nào khớp với “{ $query }”.
settings-reset-section = Đặt lại về mặc định
# $section (String) - tên của mục cài đặt.
settings-reset-section-named =
    .aria-label = Đặt lại về mặc định: { $section }
settings-reset-confirm = Đặt lại các cài đặt trong mục này về giá trị mặc định?
settings-reset = Đặt lại
settings-cancel = Hủy
settings-restart-required = Hãy khởi động lại { -brand-name } để áp dụng thay đổi này.
settings-error-generic = Không thể lưu cài đặt này. Hãy thử lại.

## Trang cài đặt: các mục

settings-section-search = Tìm kiếm
settings-section-startup = Khởi động và trang chủ
settings-section-languages = Ngôn ngữ
settings-section-privacy = Quyền riêng tư và bảo mật

## Trang cài đặt: tìm kiếm

settings-search-engine = Công cụ tìm kiếm
    .description = Được dùng khi bạn tìm kiếm từ thanh địa chỉ.
settings-search-engine-custom = Tùy chỉnh
settings-search-template = Địa chỉ tìm kiếm tùy chỉnh
    .description = Một địa chỉ https có %s ở vị trí của từ khóa tìm kiếm.
    .placeholder = https://example.com/search?q=%s
settings-error-search-template = Địa chỉ phải dùng https và chứa %s ở vị trí của từ khóa tìm kiếm.

## Trang cài đặt: khởi động và trang chủ

settings-startup = Khi { -brand-name } khởi động
settings-startup-new-tab = Mở trang thẻ mới
settings-startup-home-page = Mở trang chủ
settings-home-page = Trang chủ
    .placeholder = https://
settings-error-home-page = Hãy nhập một địa chỉ http hoặc https hợp lệ.
settings-new-tab-page = Trang thẻ mới hiển thị
settings-new-tab-page-top-sites = Các trang web thường truy cập
settings-new-tab-page-blank = Một trang trống

## Trang cài đặt: ngôn ngữ

settings-ui-language = Ngôn ngữ hiển thị
    .description = Ngôn ngữ của trình đơn, cài đặt và các trang của trình duyệt.
settings-content-languages = Ngôn ngữ ưu tiên cho trang web
    .description = Các trang web có nhiều ngôn ngữ sẽ dùng ngôn ngữ đầu tiên mà trang đó hỗ trợ.
settings-content-languages-auto = Giống ngôn ngữ hiển thị
settings-content-languages-vi-en = Tiếng Việt, sau đó là English
settings-content-languages-en-vi = English, sau đó là Tiếng Việt
# Tên ngôn ngữ được viết bằng chính ngôn ngữ đó trong cả hai danh mục.
language-vi = Tiếng Việt
language-en = English

## Trang cài đặt: quyền riêng tư và bảo mật

settings-reputation = Bảo vệ khỏi trang web và tệp tải xuống nguy hiểm (Microsoft SmartScreen)
settings-reputation-disclosure = Khi tính năng này được bật, thông tin về các trang bạn truy cập và các tệp bạn tải xuống sẽ được gửi đến Microsoft để kiểm tra.
settings-reputation-privacy-link = Tuyên bố về quyền riêng tư của Microsoft
settings-reputation-disable-title = Tắt tính năng bảo vệ?
settings-reputation-disable-body = Khi không có SmartScreen, { -brand-name } sẽ không cảnh báo bạn về các trang web lừa đảo và tệp tải xuống nguy hiểm.
settings-reputation-disable-confirm = Tắt
settings-protection-unavailable = Tính năng bảo vệ khỏi lừa đảo và phần mềm độc hại không khả dụng trên nền tảng này.
    .description = Trên nền tảng này, { -brand-name } không thể đối chiếu các trang bạn truy cập với danh sách trang web nguy hiểm. Hãy cẩn thận khi nhập thông tin cá nhân.
