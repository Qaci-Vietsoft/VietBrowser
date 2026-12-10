# Bảo vệ khỏi trang web lừa đảo và mật khẩu bị lộ

> **Bản nháp.** VietBrowser chưa chọn các nhà cung cấp dữ liệu về mối đe dọa và chưa có địa chỉ chính thức cho máy chủ bảo mật. Trang này sẽ ghi tên họ khi đã chọn. Bản tiếng Anh: [safe-browsing.en.md](safe-browsing.en.md).

## VietBrowser bảo vệ bạn khỏi những gì

- **Trang web lừa đảo và giả mạo.** Trước khi một trang thuộc trang web lừa đảo hoặc giả mạo đã biết kịp mở ra, VietBrowser hiển thị một trang cảnh báo màu đỏ thay vào đó. Nút chính đưa bạn quay lại nơi an toàn.
- **Phần mềm độc hại.** VietBrowser cảnh báo bạn trước khi mở trang web đã biết là phát tán phần mềm độc hại, và giữ lại tệp tải xuống từ địa chỉ đã biết là chứa phần mềm độc hại.
- **Mật khẩu bị lộ.** Khi bạn đăng nhập vào một trang web, VietBrowser kiểm tra xem mật khẩu đó có nằm trong một vụ rò rỉ dữ liệu đã biết hay không. Nếu có, VietBrowser khuyên bạn đổi mật khẩu. Mật khẩu bị lộ không có nghĩa là tài khoản của bạn đã bị xâm nhập. Nó có nghĩa là kẻ gian đã biết mật khẩu này, và bạn không nên dùng nó ở bất cứ đâu.

Cả hai tính năng bảo vệ đều được bật khi bạn cài VietBrowser. Bạn có thể tắt chúng:

- cảnh báo lừa đảo và phần mềm độc hại: **Cài đặt > Quyền riêng tư và bảo mật > Bảo mật**, rồi chọn **Không được bảo vệ (không khuyến nghị)**;
- cảnh báo mật khẩu bị lộ: **Cài đặt > Quyền riêng tư và bảo mật > Bảo mật**, rồi tắt **Cảnh báo bạn nếu mật khẩu bị lộ trong một sự cố rò rỉ dữ liệu**.

## Những gì được gửi đi, và gửi cho ai

### Kiểm tra các trang web bạn mở

VietBrowser giữ danh sách các trang web nguy hiểm **ngay trên thiết bị của bạn**. Nó so từng địa chỉ bạn mở với các danh sách này mà không gửi gì đi.

- **Cập nhật.** Khoảng mỗi giờ một lần, VietBrowser tải các thay đổi của danh sách từ máy chủ bảo mật của VietBrowser. Yêu cầu này ghi tên các danh sách, phiên bản hiện có trên thiết bị của bạn, cùng tên và phiên bản của trình duyệt. Nó không chứa gì về các trang bạn đã xem.
- **Tra cứu.** Đôi khi một phần của địa chỉ khớp với một mục trên thiết bị. Khi đó, VietBrowser hỏi máy chủ bảo mật các mục đầy đủ có cùng phần đầu. Yêu cầu chỉ mang 4 byte đầu tiên của mã băm (hash) của địa chỉ, là phần mà rất nhiều địa chỉ không liên quan cũng có. Nó không bao giờ mang chính địa chỉ đó.

### Kiểm tra mật khẩu của bạn

VietBrowser biến mật khẩu thành một mã băm SHA-1, là một chuỗi cố định gồm 40 ký tự, và **chỉ gửi 5 ký tự đầu** tới máy chủ bảo mật của VietBrowser. Máy chủ trả về phần đuôi của mọi mã băm mật khẩu bị lộ bắt đầu bằng 5 ký tự đó. Nó cũng thêm các mục đệm ngẫu nhiên, để độ dài câu trả lời không tiết lộ điều gì. VietBrowser so sánh các phần đuôi **ngay trên thiết bị của bạn**.

Tên người dùng, trang web, mật khẩu và phần còn lại của mã băm không bao giờ được gửi đi.

Máy chủ bảo mật tra 5 ký tự này trong bộ sưu tập mật khẩu bị lộ Pwned Passwords (haveibeenpwned.com). Đây là kế hoạch hiện tại của VietBrowser và vẫn đang được xem xét. Dịch vụ đó chỉ thấy 5 ký tự và địa chỉ của máy chủ bảo mật, không bao giờ thấy địa chỉ của bạn.

### Máy chủ bảo mật lưu những gì

Máy chủ bảo mật không ghi lại địa chỉ IP của bạn, các trang bạn xem, địa chỉ đầy đủ, mật khẩu hay mã băm mật khẩu. Nó chỉ đếm số yêu cầu và số lỗi để vận hành ổn định.

### Danh sách lấy từ đâu

Máy chủ bảo mật lập danh sách từ các nguồn dữ liệu quốc tế về lừa đảo và phần mềm độc hại, và từ các báo cáo lừa đảo tại Việt Nam. Trình duyệt của bạn chỉ liên lạc với máy chủ bảo mật của VietBrowser, không bao giờ liên lạc trực tiếp với các nhà cung cấp. Tên các nhà cung cấp sẽ được ghi ở đây khi đã chọn.

## Một trang web bị chặn nhầm

Trên trang cảnh báo, chọn **Chi tiết**, rồi chọn **Hãy cho chúng tôi biết**. Một thẻ mới mở ra một trang trên máy chủ bảo mật của VietBrowser. Trang này cho biết địa chỉ nằm trong danh sách nào và mục đó đến từ nguồn nào, đồng thời cho phép bạn báo rằng địa chỉ đó an toàn. Trên trang cảnh báo phần mềm độc hại, liên kết trong phần **Chi tiết** cho biết tính năng bảo vệ của VietBrowser đã phát hiện trang web này cũng mở ra trang đó.

Không có thông tin nào về cảnh báo được gửi đi cho đến khi bạn mở một trong các liên kết này. Khi bạn mở liên kết, địa chỉ bị chặn được gửi đến máy chủ bảo mật của VietBrowser như một phần của địa chỉ trang, giống như mọi lần truy cập trang khác; máy chủ không ghi lại địa chỉ này. Địa chỉ và ghi chú của bạn chỉ được lưu lại khi bạn gửi báo cáo.

Bạn vẫn có thể mở trang web đó và tự chịu rủi ro. Trên trang cảnh báo, chọn **Chi tiết**, rồi chọn liên kết để truy cập trang web.
