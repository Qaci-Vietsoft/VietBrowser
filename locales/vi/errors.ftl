### Trang lỗi, trang lỗi hiển thị, lỗi khởi động, trang cảnh báo chứng chỉ,
### cảnh báo HTTPS, cảnh báo trang web nguy hiểm, lời nhắc mở ứng dụng bên ngoài,
### tên quyền và thông báo của trình duyệt.

## Trang lỗi điều hướng
## Mỗi thông điệp là tiêu đề trang; .description giải thích lỗi.
## $host (String) - tên máy chủ mà trình duyệt đã cố truy cập.

error-retry = Thử lại
# $code (String) - mã lỗi kỹ thuật.
error-code = Mã lỗi: { $code }
error-name-not-resolved = Không thể truy cập trang web này
    .description = Không tìm thấy địa chỉ { $host }. Hãy kiểm tra xem bạn có gõ sai địa chỉ không.
error-connection-refused = Không thể truy cập trang web này
    .description = { $host } đã từ chối kết nối.
error-timed-out = Không thể truy cập trang web này
    .description = { $host } mất quá nhiều thời gian để phản hồi.
error-offline = Không có kết nối Internet
    .description = Hãy kiểm tra cáp mạng, modem, bộ định tuyến hoặc Wi-Fi rồi thử lại.
error-connection-failed = Không thể truy cập trang web này
    .description = Không thể kết nối tới { $host }.
error-blocked-by-policy = Trang web này bị chặn
    .description = Quyền truy cập vào { $host } đã bị chặn.
error-other = Không thể tải trang này
    .description = Đã xảy ra lỗi khi tải { $host }.

## Trang lỗi hiển thị

error-renderer-crashed = Trang này đã ngừng hoạt động
    .description = Đã xảy ra lỗi khi hiển thị trang này. Hãy tải lại trang để thử lần nữa.
error-renderer-unresponsive = Trang này không phản hồi
    .description = Bạn có thể chờ trang phản hồi hoặc tải lại trang.
error-reload = Tải lại
error-wait = Chờ

## Lỗi khởi động (thông báo của hệ điều hành)
## $engine (String) - tên bộ công cụ hiển thị web.

# $required (String) - phiên bản tối thiểu; $installed (String) - phiên bản đã cài.
runtime-update-required = { -brand-name } cần phiên bản mới hơn của công cụ hiển thị web
    .description = Cần { $engine } { $required } trở lên nhưng máy đang cài { $installed }. Hãy cập nhật rồi khởi động lại { -brand-name }.
runtime-missing = { -brand-name } không tìm thấy công cụ hiển thị web
    .description = Hãy cài đặt { $engine } rồi khởi động lại { -brand-name }.
startup-failed = { -brand-name } không khởi động được
    .description = Không mở được dữ liệu hồ sơ hoặc công cụ hiển thị web. Hãy khởi động lại { -brand-name }; nếu lỗi vẫn lặp lại, xem chi tiết trong nhật ký chẩn đoán.

## Trang cảnh báo lỗi chứng chỉ
## $host (String) - tên máy chủ có chứng chỉ không hợp lệ.

cert-error-title = Kết nối của bạn không phải là kết nối riêng tư
cert-error-intro = Kẻ tấn công có thể đang cố đánh cắp thông tin của bạn từ { $host }, ví dụ như mật khẩu, tin nhắn hoặc số thẻ.
cert-error-expired = Chứng chỉ bảo mật của { $host } đã hết hạn.
cert-error-not-yet-valid = Chứng chỉ bảo mật của { $host } chưa có hiệu lực. Ngày giờ trên máy tính của bạn có thể không chính xác.
cert-error-untrusted-issuer = Chứng chỉ bảo mật của { $host } không do một tổ chức đáng tin cậy cấp.
cert-error-hostname-mismatch = Chứng chỉ bảo mật này được cấp cho một trang web khác, không phải { $host }.
cert-error-revoked = Chứng chỉ bảo mật của { $host } đã bị thu hồi.
cert-error-invalid = Chứng chỉ bảo mật của { $host } không hợp lệ.
cert-error-back = Quay lại trang an toàn
cert-error-advanced = Nâng cao
cert-error-proceed = Tiếp tục truy cập { $host } (không an toàn)
cert-error-hsts = Bạn không thể tiếp tục truy cập { $host } vì trang web này yêu cầu kết nối bảo mật.

## Cảnh báo ưu tiên HTTPS
## $host (String) - tên máy chủ không hỗ trợ HTTPS.

https-first-title = Không có kết nối bảo mật
https-first-body = { $host } không hỗ trợ kết nối bảo mật. Người khác có thể đọc hoặc thay đổi thông tin mà bạn gửi hoặc nhận trên trang web này.
https-first-continue = Tiếp tục truy cập trang web
https-first-back = Quay lại

## Trang cảnh báo trang web nguy hiểm (SmartScreen)
## $host (String) - tên máy chủ bị gắn cờ.

reputation-warning-title = Trang web nguy hiểm
reputation-warning-phishing = { $host } có thể lừa bạn làm điều nguy hiểm, chẳng hạn như cài đặt phần mềm hoặc tiết lộ thông tin cá nhân.
reputation-warning-malware = { $host } có thể cố cài đặt các chương trình nguy hiểm vào máy tính của bạn.
reputation-warning-back = Quay lại trang an toàn
reputation-warning-proceed = Tiếp tục truy cập { $host } (không an toàn)

## Lời nhắc mở ứng dụng bên ngoài
## $origin (String) - trang đã yêu cầu; $app (String) - ứng dụng sẽ được mở.

external-protocol-title = Mở { $app }?
external-protocol-body = { $origin } muốn mở liên kết này bằng { $app }.
external-protocol-open = Mở { $app }
external-protocol-cancel = Hủy
# Dùng làm $app khi hệ điều hành không cho biết tên ứng dụng.
external-protocol-default-mail = ứng dụng email mặc định
external-protocol-unknown-app = một ứng dụng bên ngoài

## Tên quyền (hiển thị trong chỉ báo quyền)

permission-camera = Máy ảnh
permission-microphone = Micrô
permission-geolocation = Vị trí
permission-notifications = Thông báo
permission-clipboard-read = Khay nhớ tạm
permission-midi-sysex = Thiết bị MIDI
permission-window-management = Quản lý cửa sổ
permission-local-fonts = Phông chữ trên máy
permission-other = Quyền khác

## Thông báo của trình duyệt

notice-settings-reset = Không thể đọc cài đặt của bạn nên cài đặt đã được đặt lại về mặc định. Bản sao lưu của cài đặt trước đó vẫn được giữ lại.
notice-history-reset = Không thể đọc lịch sử duyệt web của bạn nên lịch sử đã được đặt lại. Bản sao lưu của lịch sử trước đó vẫn được giữ lại.
notice-tab-creation-failed = Không thể mở thẻ mới. Hãy thử lại.
notice-recovery-stopped = Các trang web đã ngừng hoạt động nhiều lần nên { -brand-name } đã dừng tự động mở lại. Hãy khởi động lại { -brand-name } để tiếp tục.
notice-restart = Khởi động lại
notice-dismiss = Đóng
