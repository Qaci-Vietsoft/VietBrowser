# Sức khỏe trình duyệt

> **Bản nháp.** Bảng Sức khỏe vẫn đang được kiểm tra trên Windows và macOS, và biểu tượng của nó có thể thay đổi. Bản tiếng Anh: [health.en.md](health.en.md).

Bảng Sức khỏe cho bạn thấy ở một chỗ: máy tính và VietBrowser đang làm việc nặng đến đâu, tab và tiện ích nào dùng nhiều nhất, và vài cách để giảm tải.

## Mở bảng Sức khỏe

- Nhấn nút **Sức khỏe** trên thanh công cụ. Nút này có sẵn khi bạn cài VietBrowser. Nhấn lại nút, hoặc nhấn Esc, để đóng bảng.
- Nếu bạn đã bỏ ghim nút, hãy mở trình đơn của trình duyệt, rồi chọn **Công cụ khác > Sức khỏe trình duyệt**.
- Trong bảng, **Xem chi tiết** mở trang Sức khỏe đầy đủ, `chrome://vietbrowser-health`.

## Bảng cho biết những gì

**Một dòng tình trạng.** Dòng này là **Ổn định**, **Hơi chậm** hoặc **Đang quá tải**. Khi không ổn định, nó nói lý do, ví dụ "Một tab đang dùng nhiều CPU", "Máy đang thiếu bộ nhớ", "Ổ đĩa sắp đầy" hoặc "Pin sắp hết".

Khi tình trạng chuyển sang **Đang quá tải**, nút Sức khỏe hiện một chấm đỏ, kể cả khi bảng đang đóng. Đưa con trỏ lên nút để xem lý do. Chấm đỏ mất đi khi máy trở lại bình thường hoặc khi bạn mở bảng. VietBrowser dùng chấm đỏ này thay cho cảnh báo hiệu suất riêng của Chromium.

**Mỗi phần của máy tính là một thẻ**, có biểu tượng và con số riêng:
- **Bộ nhớ:** bộ nhớ đang dùng trên tổng bộ nhớ, và bên dưới là **Trình duyệt**: VietBrowser dùng bao nhiêu.
- **CPU:** mức dùng bộ xử lý, và bên dưới là phần của VietBrowser.
- **Ổ đĩa:** dung lượng trống trên ổ đĩa chứa dữ liệu VietBrowser.
- **Pin**, nếu máy có pin: mức pin, pin có đang sạc không, và thời gian còn lại khi hệ điều hành cho biết.

Các nút và công tắc giúp giảm tải nằm ngay trên thẻ mà chúng giúp (xem bên dưới). Nút chỉ hiện khi làm được việc gì đó: bạn sẽ không thấy nút bị làm mờ.

**Tab và tiện ích dùng nhiều nhất:** năm mục dùng nhiều bộ nhớ nhất. Nhấn tiêu đề cột **CPU** để xem năm mục dùng nhiều CPU nhất, và **Bộ nhớ** để quay lại.

Trang Sức khỏe đầy đủ có cùng các thẻ đó, kèm một đường nhỏ cho thấy mỗi giá trị thay đổi ra sao trong lúc trang đang mở. Các thẻ ở đây thêm bộ nhớ đồ họa của VietBrowser và tốc độ tải xuống, tải lên hiện tại. Bên dưới, một bảng liệt kê mọi tab và tiện ích; các phần khác của trình duyệt gộp thành một dòng ở cuối. Bạn có thể sắp xếp theo bộ nhớ, CPU hoặc mạng. Khi mở nhiều cửa sổ, một cột cho biết mỗi tab ở cửa sổ nào. Trang cũng có liên kết tới Trình quản lý tác vụ (xem chi tiết các phần khác), Cài đặt > Hiệu suất và Xóa dữ liệu duyệt web.

**Những gì bảng không hiển thị:**
- các ứng dụng khác và tiến trình của chúng;
- từng tab ẩn danh: chúng chỉ hiện thành một dòng với số tab và tổng mức dùng, không có tiêu đề hay địa chỉ;
- từng tab của các hồ sơ khác: mỗi hồ sơ là một dòng với tên hồ sơ và tổng mức dùng;
- mức dùng bộ xử lý đồ họa (GPU) và tốc độ mạng của cả máy.

## Bạn có thể làm gì

- **Cho một tab ngủ.** Tab vẫn nằm trên dải tab và trả lại bộ nhớ. Tab sẽ tải lại khi bạn chọn nó. Tab bạn đang xem thì không cho ngủ được. Một số tab được giữ thức, ví dụ tab đang phát âm thanh, đang dùng máy ảnh, micrô hoặc chia sẻ màn hình, hoặc có biểu mẫu bạn chưa gửi. Với những tab này, bảng nói lý do thay vì hiện nút.
- **Cho N tab không dùng ngủ**, trên thẻ Bộ nhớ. Một nút cho mọi tab nền có thể ngủ được đi ngủ. Trước khi bạn nhấn, nút cho biết bao nhiêu tab và khoảng bao nhiêu bộ nhớ. Nút chỉ hiện khi có tab ngủ được.
- **Đóng N tab trùng**, phía trên các thẻ, chỉ khi bạn có tab trùng. Các tab có địa chỉ giống hệt nhau, kể cả phần sau dấu "#", được coi là trùng. VietBrowser giữ lại một tab trong mỗi nhóm: tab bạn đang xem, nếu không thì một tab đã ghim, nếu không nữa thì tab bạn dùng gần nhất. Tab đã ghim không bao giờ bị đóng. Trang nào hỏi "Rời khỏi trang web?" sẽ giữ lại tab của nó nếu bạn chọn ở lại. Trong ít nhất 10 giây, nút **Hoàn tác** mở lại các tab đã đóng đúng chỗ cũ. Sau đó, bạn vẫn tìm lại được chúng trong trình đơn Lịch sử.
- **Xóa tệp lưu tạm**, trên thẻ Ổ đĩa. Bảng cho biết ảnh và tệp lưu tạm đang chiếm khoảng bao nhiêu dung lượng. Khi xóa, thông tin đăng nhập, lịch sử, mật khẩu đã lưu và dữ liệu trang web vẫn được giữ lại. Muốn xóa nhiều hơn, hãy dùng Xóa dữ liệu duyệt web.
- **Tiết kiệm bộ nhớ**, trên thẻ Bộ nhớ, và **Tiết kiệm pin**, trên thẻ Pin. Hai công tắc này là cùng cài đặt với Cài đặt > Hiệu suất. Tiết kiệm pin chỉ hiện trên máy có pin. Nếu tổ chức của bạn quản lý một cài đặt, công tắc vẫn hiện nhưng không đổi được.

Các thao tác này chỉ tác động tới tab và dữ liệu của chính VietBrowser. Chúng không bao giờ đóng, xóa hay thay đổi ứng dụng khác hoặc tệp của chúng.

## Bảng giữ lại và gửi đi những gì

- VietBrowser chỉ đo các giá trị này **khi bảng đang mở hoặc trang Sức khỏe đang hiện trên màn hình**, và dừng đo trong vòng 2 giây sau khi bạn đóng.
- Nó **không ghi gì xuống ổ đĩa**: không giá trị nào, không tiêu đề tab, không địa chỉ. Các xu hướng ngắn trên trang Sức khỏe chỉ nằm trong bộ nhớ và mất đi khi bạn đóng trang.
- Nó **không gửi gì đi đâu cả**. Bảng và trang tải mọi thứ từ bên trong VietBrowser và không tự gửi yêu cầu mạng nào. Trang web không thể mở hay đọc chúng.
