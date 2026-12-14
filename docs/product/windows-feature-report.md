# VietBrowser cho Windows: báo cáo tính năng

*Bản thử nghiệm 0.1.0, dựa trên Chromium 156.0.8078.149, Windows 64-bit. Ngày 13/12/2026. Đây không phải bản phát hành.*

## 1. Tóm tắt

Thư mục `windows` gồm bộ cài VietBrowser cho Windows 64-bit, mã kiểm tra SHA-256 và hướng dẫn cài. Bộ cài này đã được cài và chạy thử trên một máy ảo Windows 11.

- **Đã làm và đã kiểm trên Windows:** giao diện riêng theo nhận diện VietSoft, tiếng Việt và tiếng Anh, tắt các dịch vụ gửi dữ liệu về Google, HTTPS mặc định, xóa toàn bộ lịch sử của một trang web.
- **Đã làm nhưng chưa bật trong bản này:** cảnh báo trang lừa đảo và cảnh báo mật khẩu bị lộ. Phần trình duyệt đã xong và đã kiểm với máy chủ thử nghiệm, nhưng chưa có máy chủ thật.
- **Chưa có:** ký số, tự động cập nhật, bản macOS, tìm kiếm không dấu, đồng bộ, trợ lý AI.
- **Kiểm thử trên Windows 11:** 182/182 bài kiểm thử tự động đạt; cài và chạy thật đạt 14/14 mục.

Ý nghĩa trạng thái:

- **Xong:** đã làm và đã kiểm trên Windows 11.
- **Một phần:** mới làm được một phần, hoặc đã làm nhưng chưa dùng được trong bản này.
- **Chưa có:** chưa làm.

| Nhóm | Xong | Một phần | Chưa có |
|---|---|---|---|
| Giao diện người dùng | 5 | 1 | 1 |
| Tiếng Việt và ngôn ngữ | 4 | 1 | 1 |
| Bảo mật và quyền riêng tư | 3 | 7 | 1 |
| Hệ thống và hạ tầng | 4 | 2 | 6 |
| **Tổng** | **16** | **11** | **9** |

## 2. Giao diện người dùng

| Tính năng | Trạng thái | Kiểm trên Windows |
|---|---|---|
| **Tên và logo VietBrowser.** Logo VietSoft của VietBrowser; trang Giới thiệu ghi tên VietBrowser, phiên bản của VietBrowser và của Chromium, và ghi rõ đây là bản phát triển. Trang web nhận diện trình duyệt là "VietBrowser". | Xong | 7 bài đạt |
| **Khung trình duyệt riêng.** Thanh thẻ, thanh công cụ và ô địa chỉ theo thiết kế VietSoft: khung xám trung tính, điểm nhấn màu chàm, biểu tượng nét. | Xong | 28 bài đạt |
| **Màu giao diện mặc định.** Màu chàm của VietSoft. Người dùng vẫn đổi được màu, và lựa chọn được giữ sau khi mở lại. | Xong | 7 bài đạt |
| **Trang thẻ mới riêng.** Ô tìm kiếm, 6 ô ứng dụng VietSoft (Store, VietMail, VietCalendar, VietWord, VietCell, VietNotion) ghi "Sắp ra mắt", và nút mở cửa sổ ẩn danh. Mở trang không gửi gì lên mạng. | Một phần | 25 bài đạt. Các ô ứng dụng chưa mở được trang nào vì chưa có địa chỉ (câu 21 trong bảng câu hỏi) |
| **Xóa toàn bộ lịch sử của một trang web.** Trên trang Lịch sử, mục "Xoá mọi lượt truy cập trang web này" xóa mọi lần truy cập trang đó và các tên miền con. Chromium gốc chỉ xóa được tối đa 150 mục đang hiện. | Xong | 8 bài đạt. Chưa thử bằng tay trên bản đã cài |
| **Chức năng duyệt web cơ bản của Chromium.** Thẻ, cửa sổ, lịch sử, tải tệp, phím tắt, hộp thoại của trang, xin quyền, trang lỗi, toàn màn hình, cài đặt được giữ sau khi mở lại. | Xong | 31 bài đạt; cài và chạy thật 14/14 mục |
| **Xem phim có bản quyền và video H.264.** Ví dụ Netflix, FPT Play, nhiều video MP4 trên báo điện tử. | Chưa có | Chờ giấy phép Widevine và H.264 (câu 13 và 14) |

## 3. Tiếng Việt và ngôn ngữ

| Tính năng | Trạng thái | Kiểm trên Windows |
|---|---|---|
| **Giao diện tiếng Việt và tiếng Anh.** Chỉ có hai ngôn ngữ này; máy dùng ngôn ngữ khác thì giao diện là tiếng Anh. | Xong | 3 bài đạt |
| **Tự chọn ngôn ngữ theo Windows khi mở lần đầu.** Tiếng Việt đứng trước tiếng Anh trong danh sách ngôn ngữ của Windows thì giao diện là tiếng Việt, ngược lại là tiếng Anh. | Xong | 7 bài đạt. Thử thật trên bản đã cài: đổi Windows sang tiếng Việt thì trang Phiên bản ghi "Giới thiệu Phiên bản", đổi lại tiếng Anh thì ghi "About Version" |
| **Đổi ngôn ngữ trong Cài đặt.** Chọn ngôn ngữ, bấm Khởi động lại; trình duyệt mở lại đủ các cửa sổ và thẻ cũ. | Xong | 1 bài đạt |
| **Ngôn ngữ ưu tiên gửi cho trang web.** Khi giao diện là tiếng Việt, trang web nhận tiếng Việt là ngôn ngữ ưu tiên. | Xong | 4 bài đạt |
| **Gõ tiếng Việt trong ô địa chỉ và ô tìm kiếm của Cài đặt.** Gõ Telex không bị lặp chữ khi ô địa chỉ hiện gợi ý. | Một phần | 4 bài đạt. Chưa thử với bộ gõ thật trên Windows (Unikey, EVKey, bàn phím Telex của Windows); trên Linux đã thử với Unikey |
| **Tìm lịch sử không dấu.** Gõ "da nang" thì ra trang "Đà Nẵng". | Chưa có | Mới có kế hoạch |

## 4. Bảo mật và quyền riêng tư

| Tính năng | Trạng thái | Kiểm trên Windows |
|---|---|---|
| **Không gửi dữ liệu về Google.** Tắt đăng nhập vào trình duyệt, đồng bộ, thống kê sử dụng, báo lỗi, dịch trang, gợi ý và tải trước của Google, kiểm tra mật khẩu bị lộ qua Google, và AI Mode. Bản build không chứa khóa API của Google. Cài đặt ghi rõ các mục này là "không khả dụng". | Xong | 28 bài đạt |
| **Đăng nhập Google trên trang web vẫn dùng được.** Đăng nhập Gmail hay YouTube trên trang web như bình thường; chỉ đăng nhập vào chính trình duyệt bị tắt. | Xong | 4 bài đạt, với trang thử nghiệm |
| **HTTPS mặc định.** Gõ địa chỉ không có "https" thì trình duyệt thử HTTPS trước; trang chỉ có HTTP thì hiện cảnh báo trước khi mở; địa chỉ mạng nội bộ (ví dụ 192.168.0.1) không bị đổi. | Xong | 4 bài đạt, với máy chủ thử nghiệm |
| **Cảnh báo trang lừa đảo.** Danh sách trang lừa đảo lấy từ máy chủ bảo mật của VietBrowser; trình duyệt chỉ gửi một phần mã băm, không gửi địa chỉ web. | Một phần | 16 bài đạt với máy chủ thử nghiệm. Bản này chưa bật: chưa có máy chủ thật và nguồn dữ liệu (VietShield, Quyết định 2 và 3) |
| **Cảnh báo mật khẩu bị lộ.** Khi đăng nhập trang web, hoặc trong Cài đặt, kiểm tra mật khẩu có nằm trong dữ liệu bị lộ không; chỉ gửi 5 ký tự đầu của mã băm. | Một phần | Đạt với máy chủ thử nghiệm (trong 16 bài trên). Bản này chưa bật, cùng lý do |
| **Cảnh báo tên miền nhái trang Việt Nam.** Ví dụ một tên miền gần giống tên miền của ngân hàng. | Một phần | 3 bài đạt. Máy mới cài hoặc không có mạng chưa có cảnh báo (câu 19) |
| **Danh sách tính năng bảo mật của Chrome.** Các tính năng bảo mật Chrome đang bật đã được rà và ghi lại, kèm lý do. | Một phần | 2 bài đạt. Việc tự áp dụng danh sách khi build chưa làm |
| **Hộp cát và cách ly trang web (từ Chromium).** Trang web không đọc được dữ liệu của trang khác hay của trình duyệt. | Một phần | Có trong 31 bài cơ bản. Hộp cát cho phần mạng trên Windows chờ quyết định (câu 20) |
| **Danh sách máy chủ mà trình duyệt kết nối.** Công bố mọi máy chủ trình duyệt kết nối tới, và kiểm tra tự động. | Một phần | Mới kiểm trên Linux; 5 máy chủ của Google còn chờ quyết định (câu 15) |
| **Cập nhật bản vá bảo mật của Chromium.** | Một phần | Đã có công cụ; chưa chạy thử một lần cập nhật thật |
| **Mã hóa mật khẩu đã lưu, gắn với ứng dụng (Windows).** Chống phần mềm độc hại lấy mật khẩu đã lưu. | Chưa có | Cần bộ cài cho toàn máy |

## 5. Hệ thống và hạ tầng

| Tính năng | Trạng thái | Kiểm trên Windows |
|---|---|---|
| **Nền tảng Chromium 156.** Kênh Extended Stable, với 33 bản vá riêng của VietBrowser. | Xong | Toàn bộ kiểm thử |
| **Build bản Windows 64-bit trên máy chủ Linux.** Build đầy đủ mất khoảng 2 giờ; build lại phần đã sửa mất vài phút. | Xong | Bộ cài trong thư mục này |
| **Máy ảo Windows 11 để kiểm thử tự động.** Cài, chạy thử và chạy toàn bộ kiểm thử bằng lệnh từ máy chủ Linux. Bản Windows dùng thử hết hạn ngày 13/3/2027. | Xong | |
| **Kiểm thử tự động.** 182 bài trên Windows, 186 bài trên Linux, 288 bài cho các công cụ, và kiểm tra cài và chạy thật. | Xong | 182/182 |
| **Bộ cài Windows.** Cài cho người dùng hiện tại; tạo lối tắt "VietBrowser" trong menu Start và trên màn hình; có mục gỡ cài đặt "VietBrowser". | Một phần | Cài và chạy thật 14/14 mục. Chưa ký số; vẫn cài vào thư mục "Chromium" và ghi nhà phát hành "The Chromium Authors" (câu 1 đến 3) |
| **Máy chủ bảo mật của VietBrowser.** Phần mềm máy chủ cho danh sách lừa đảo và kiểm tra mật khẩu bị lộ. | Một phần | Đã viết và chạy với dữ liệu thử; chưa triển khai, chưa có nguồn dữ liệu thật |
| **Tự động cập nhật trình duyệt.** | Chưa có | Cần máy chủ cập nhật và chữ ký số |
| **Ký số bộ cài Windows, công chứng bản macOS.** | Chưa có | Chờ chứng chỉ (câu 3 và 4) |
| **Bản macOS.** | Chưa có | Chờ máy Mac (câu 6) |
| **Windows 10 và Windows chip ARM.** | Chưa có | Chưa build bản ARM, chưa có máy để thử (câu 9) |
| **Báo cáo lỗi và thống kê sử dụng.** | Chưa có | Câu 32 |
| **Đồng bộ, Store, trợ lý AI.** | Chưa có | Các giai đoạn sau (câu 30, 33 đến 35) |

## 6. Kết quả kiểm thử trên Windows 11

Máy kiểm thử: Windows 11 Enterprise 25H2 bản dùng thử, chạy trong máy ảo 8 nhân, 16 GB bộ nhớ, không có card đồ họa.

| Kiểm tra | Kết quả | Thời gian |
|---|---|---|
| Cài bằng bộ cài rồi chạy thật: mở trang HTTPS, thẻ mới, cửa sổ mới, thoát, lịch sử còn giữ | 14/14 mục đạt | 33 giây |
| Kiểm thử đơn vị | 42/42 đạt | 2 giây |
| Kiểm thử trình duyệt | 182/182 đạt, không bài nào bị bỏ qua | 6 phút 33 giây |
| Nhóm kiểm thử bảo mật, chạy lại 3 lần | 48/48 đạt | khoảng 2,5 phút mỗi lần |
| Ngôn ngữ theo Windows, trên bản đã cài | Đúng cả 3 lần: tiếng Anh, tiếng Việt, rồi tiếng Anh | khoảng 40 giây mỗi lần |

Cùng mã nguồn này, trên Linux: 186/186 bài kiểm thử trình duyệt và 43/43 bài kiểm thử đơn vị đạt.

## 7. Giới hạn của bản thử nghiệm

- **Chưa ký số.** Khi mở bộ cài, Windows SmartScreen hiện cảnh báo; bấm "Thông tin thêm" rồi "Vẫn chạy". Máy do công ty quản lý có thể chặn hẳn.
- **Cài vào thư mục của Chromium.** Bộ cài dùng thư mục `%LOCALAPPDATA%\Chromium\Application` và ghi nhà phát hành là "The Chromium Authors". Nếu máy đã cài Chromium, hai bản dùng chung thư mục này, nên chỉ cài trên máy chưa có Chromium.
- **Không tự cập nhật.** Muốn có bản mới thì phải cài lại.
- **Cảnh báo lừa đảo và mật khẩu bị lộ chưa hoạt động.** Cài đặt ghi các mục này là "không khả dụng".
- **Không xem được phim có bản quyền và video H.264.**
- **Mới thử trên một máy ảo Windows 11.** Chưa thử trên Windows 10, trên máy thật, hay trên máy có card đồ họa.

## 8. Cài đặt và gỡ bỏ

- **Kiểm tra tệp (không bắt buộc):** trong PowerShell, chạy `Get-FileHash .\VietBrowser-0.1.0-dev-Setup-x64.exe` và so với mã trong `SHA256SUMS.txt`.
- **Cài:** mở `VietBrowser-0.1.0-dev-Setup-x64.exe`; nếu SmartScreen cảnh báo, bấm "Thông tin thêm" rồi "Vẫn chạy". Sau đó mở VietBrowser từ menu Start hoặc từ lối tắt trên màn hình.
- **Gỡ:** Cài đặt Windows, Ứng dụng, Ứng dụng đã cài, chọn VietBrowser, rồi Gỡ cài đặt.
