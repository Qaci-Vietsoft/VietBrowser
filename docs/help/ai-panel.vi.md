# Tiện ích AI

> **Bản nháp.** Tiện ích AI vẫn đang được kiểm tra trên Windows và macOS. Danh sách nhà cung cấp, tên gọi và biểu tượng có thể thay đổi. Bản tiếng Anh: [ai-panel.en.md](ai-panel.en.md).

Tiện ích AI mở trang web của một trợ lý AI ngay bên cạnh trang bạn đang đọc. Bạn chọn trợ lý mình muốn dùng: Claude, ChatGPT, Gemini hoặc Perplexity. Bạn trò chuyện trực tiếp với công ty đó, theo điều khoản của họ, bằng tài khoản của chính bạn. VietBrowser không đứng giữa và không thu phí.

## Mở Tiện ích AI

- Nhấn nút **Tiện ích AI** (hình robot) trên thanh công cụ. Nhấn lại nút để đóng bảng.
- Nếu bạn đã bỏ ghim nút, hãy mở trình đơn của trình duyệt, rồi chọn **Tiện ích AI**.
- Bảng dùng chung cho cả cửa sổ: khi bạn chuyển sang tab khác, cuộc trò chuyện vẫn còn đó.

## Chọn nhà cung cấp và đăng nhập

- Lần đầu mở, bảng hiện **Chọn nhà cung cấp AI**. Nhấn tên một nhà cung cấp để mở trang web của họ trong bảng.
- Muốn đổi, dùng ô **Nhà cung cấp AI** ở đầu bảng. VietBrowser nhớ lựa chọn của bạn cho lần sau.
- Đăng nhập ngay trong bảng như trên trang web thường. Nếu nhà cung cấp cho đăng nhập bằng Google, Apple hay Microsoft, trang đăng nhập đó cũng mở trong bảng hoặc trong một cửa sổ nhỏ.
- Nếu bạn đã đăng nhập vào nhà cung cấp trong một tab, bảng cũng sẽ đăng nhập sẵn. Nếu bạn đăng xuất trong bảng, các tab của nhà cung cấp đó cũng đăng xuất.
- VietBrowser không tự điền mật khẩu đã lưu vào bảng. Nếu cần mật khẩu đã lưu, hãy đăng nhập trong một tab.

## Hỏi về đoạn chữ đã chọn

Chọn một đoạn chữ trên trang, nhấn chuột phải, rồi chọn **Hỏi Tiện ích AI**. Bảng mở ra và gửi câu hỏi, bằng ngôn ngữ của giao diện (tiếng Việt nếu bạn dùng VietBrowser bằng tiếng Việt), cho nhà cung cấp bạn đã chọn. Câu trả lời hiện trong bảng.

Nhà cung cấp nhận:
- tiêu đề trang;
- địa chỉ trang, bỏ phần sau dấu "?" và "#" (phần này thường chứa thông tin riêng của bạn);
- đoạn chữ bạn đã chọn.

Nếu đoạn chữ quá dài, chỉ phần đầu được gửi, và bảng sẽ nói điều đó.

Với Claude, muốn Claude đọc và làm việc với cả trang, hãy dùng **Claude in Chrome**: xem [Tác tử AI](ai-agent.vi.md). Bảng không có nút gửi cả trang. Một số nhà cung cấp (hiện là Gemini) không nhận câu hỏi từ trình duyệt. Khi đó, câu hỏi được chép sẵn, và bạn chỉ cần dán vào ô nhập của họ.

## Đồng ý trước khi gửi

Lần đầu bạn hỏi một nhà cung cấp về đoạn chữ đã chọn, bảng hỏi **Gửi cho Claude?** (hoặc tên nhà cung cấp bạn chọn). Lời hỏi nói rõ công ty nào sẽ nhận và nhận những gì.

- **Đồng ý** thì gửi. **Không** thì không gửi gì cả.
- Nếu đánh dấu **Không hỏi lại với ...**, VietBrowser nhớ câu trả lời cho nhà cung cấp đó.
- Muốn được hỏi lại, mở **Cài đặt > AI trong VietBrowser**, tìm mục **Nhà cung cấp không hỏi lại**, rồi nhấn **Xóa** bên cạnh nhà cung cấp.

## Nội dung trang có thể chứa lời dặn cho AI

Một trang web có thể viết sẵn những câu nhằm "ra lệnh" cho trợ lý AI, đôi khi giấu ở chỗ bạn không nhìn thấy. VietBrowser có ghi rõ cho trợ lý biết rằng nội dung đó do trang web viết, không phải lời của bạn. Dù vậy, hãy đọc câu trả lời một cách thận trọng. Đừng làm theo những gì trợ lý bảo bạn làm, như mở liên kết, tải tệp hay nhập thông tin, nếu bạn không chắc chắn.

## Khi nào không dùng được

- Không có nút và bảng trong cửa sổ ẩn danh và cửa sổ khách.
- **Hỏi Tiện ích AI** không có trên trang của trình duyệt và tệp trên máy, trên trang lỗi và trang cảnh báo, và trên trang có ô mật khẩu.
- Bảng không hỏi quyền dùng camera, micrô, vị trí hay gửi thông báo. Nếu cần những thứ này, hãy dùng **Mở trong tab**.

## Mở trong tab và liên kết

- **Mở trong tab** mở trang đang hiện trong bảng (thường là cuộc trò chuyện của bạn) trong một tab mới, nơi bạn có thêm chỗ và mọi chức năng của trang.
- Liên kết tới trang web khác trong câu trả lời sẽ mở trong tab mới, không mở trong bảng.
- Bạn vẫn tải tệp lên được từ bảng. Tệp tải về từ bảng nằm trong danh sách tệp đã tải xuống như thường lệ.

## VietBrowser gửi đi những gì

- Trước khi bạn mở bảng và chọn một nhà cung cấp, VietBrowser **không kết nối tới nhà cung cấp nào**.
- Sau đó, bảng là trang web của nhà cung cấp, với cookie và dữ liệu của họ như trong một tab. Những gì bạn viết trong bảng là giữa bạn và công ty đó.
- **Hỏi Tiện ích AI** chỉ gửi đoạn chữ đã chọn khi bạn chọn mục đó, và chỉ sau khi bạn đồng ý.
