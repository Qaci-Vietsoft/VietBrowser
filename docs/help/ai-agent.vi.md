# Claude điều khiển trình duyệt

> **Bản nháp.** Hiện tính năng này chỉ có trong bản phát triển của VietBrowser. Bản phát hành chỉ có tính năng này sau khi chủ sản phẩm quyết định. Tính năng đã được kiểm tra trên Linux và Windows 11; chưa được kiểm tra trên macOS. Bản tiếng Anh: [ai-agent.en.md](ai-agent.en.md).

Có hai cách để Claude dùng trình duyệt. Cả hai đều nằm trong bảng **Tiện ích AI** ([ai-panel.vi.md](ai-panel.vi.md)) khi bạn chọn Claude:

- **Claude in Chrome**, tiện ích trình duyệt của Anthropic: dễ nhất, không cần gõ lệnh. Claude làm việc trong bảng bên, theo quy tắc của Anthropic.
- **Claude Code**, dành cho nhà phát triển: chương trình dòng lệnh của Anthropic, kết nối với tác tử riêng của VietBrowser, theo các quy tắc ở phần còn lại của trang này.

## Claude in Chrome

Trong bảng, khi đã chọn Claude, trước khi cài tiện ích, một dòng ngắn ghi "Claude in Chrome: Claude làm việc ngay trên các tab của bạn. Cần gói Claude trả phí; Anthropic chỉ hỗ trợ chính thức Google Chrome."

- **Cài Claude in Chrome** mở trang của tiện ích trên Cửa hàng Chrome trực tuyến, trong thẻ mới. Cài ở đó; trình duyệt sẽ hỏi bạn xác nhận. Cửa hàng có thể gợi ý chuyển sang Google Chrome; bạn vẫn thêm được tiện ích. VietBrowser không bao giờ tự cài nó.
- Khi tiện ích đã cài và đang bật, dòng ghi chú ẩn đi và nút đổi thành **Mở Claude in Chrome**, mở tiện ích trong bảng bên, thay chỗ bảng Tiện ích AI, giống như khi bấm nút của chính tiện ích trên thanh công cụ. Đăng nhập Claude ở đó.
- Nếu bảng của tiện ích không mở ra, nút được thay bằng dòng "Mở Claude từ nút Tiện ích trên thanh công cụ": hãy dùng nút của tiện ích ở đó.
- Nếu bạn tắt hoặc gỡ tiện ích, bảng lại đề nghị cài.

Nên biết:

- Cần **gói Claude trả phí**. Tiện ích làm việc trực tiếp với Anthropic, theo gói của bạn và điều khoản của Anthropic; VietBrowser không gửi gì.
- Anthropic chỉ hỗ trợ chính thức Claude in Chrome trên Google Chrome. Tiện ích đã chạy được trong bản phát triển của VietBrowser ngày 18/12/2026, nhưng nếu một bản cập nhật của tiện ích làm nó không chạy ở đây nữa, hãy dùng Claude Code.
- **Tiện ích theo quy tắc riêng của nó, không theo quy tắc của VietBrowser.** Tiện ích hỏi các quyền riêng và chặn các nhóm trang riêng (ví dụ ngân hàng và các trang tài chính khác). Khi tiện ích thao tác trong một tab, trình duyệt hiện thanh báo tiện ích đang gỡ lỗi trình duyệt. Nhóm tab "Claude", các câu hỏi về trang web, các xác nhận và các trang bị chặn mô tả bên dưới là của VietBrowser, và chỉ áp dụng cho Claude Code.

## Dành cho nhà phát triển: Claude Code

Khi bật cài đặt này, **Claude Code** trên máy tính của bạn có thể mở và dùng các tab của VietBrowser: tìm kiếm, đọc bài báo, điền ô tìm kiếm, v.v. Claude chỉ làm việc trong nhóm tab tên "Claude", và trình duyệt hỏi bạn trước khi Claude dùng mỗi trang web.

- Claude Code là chương trình của Anthropic. Bạn dùng Claude Code của chính mình, với tài khoản và gói dịch vụ của bạn. VietBrowser không đứng giữa và không thu phí.
- Các quy tắc do chính trình duyệt áp dụng, không phải do Claude: kể cả khi Claude bị đánh lừa, nó cũng không vượt qua được.

## Bật tính năng

Trong hồ sơ mới, cài đặt này đang tắt. Có hai cách bật:

- Mở **Cài đặt > AI trong VietBrowser** và bật **Claude điều khiển trình duyệt**.
- Hoặc mở bảng **Tiện ích AI** ([ai-panel.vi.md](ai-panel.vi.md)) và chọn Claude. Bên dưới Claude in Chrome, nhấn dòng **Dành cho nhà phát triển: Claude Code** để mở ra. Phần này ghi "Đang tắt. Bật lên để Claude Code trên máy này dùng các tab của trình duyệt." Nhấn **Bật**. Khi cài đặt đang bật, dòng này tự mở sẵn, có câu lệnh và, trong một phiên, các trang được phép và nút **Dừng**.

Cửa sổ ẩn danh và cửa sổ khách không có cài đặt này, và Claude không bao giờ dùng được tab của chúng.

## Kết nối Claude Code

Khi đã bật, bảng ghi "Đang chờ Claude Code. Thêm VietBrowser vào Claude Code bằng lệnh:", kèm câu lệnh và nút **Sao chép**. Dán câu lệnh vào cửa sổ dòng lệnh (terminal), chỉ cần một lần:

```sh
claude mcp add vietbrowser -- "<thư mục của VietBrowser>/vietbrowser-agent-mcp"
```

- Trên Windows, chương trình là `vietbrowser-agent-mcp.exe`, nằm trong thư mục của phiên bản đã cài. Sau khi VietBrowser cập nhật, hãy chạy `claude mcp remove vietbrowser`, rồi chạy câu lệnh sao chép lại từ bảng.
- Nếu bạn mở VietBrowser với `--user-data-dir`, câu lệnh được sao chép đã có sẵn tham số đó. Hãy dùng câu lệnh trong bảng thay vì tự gõ.
- Trong Claude Code, lệnh `/mcp` cho biết `vietbrowser` đã kết nối chưa. Sau đó, giao việc bằng lời thường, ví dụ "tìm công ty FPT trên vnexpress.net rồi tóm tắt bài đầu tiên".

Nếu VietBrowser chưa chạy, hoặc cài đặt đang tắt, Claude Code hiện thông báo nói rõ điều đó (bằng tiếng Anh và tiếng Việt). Hãy mở VietBrowser hoặc bật cài đặt, rồi kết nối lại bằng `/mcp`.

### Ảnh Docker có màn hình

Nếu VietBrowser chạy trong ảnh Docker có màn hình ([tools/vietbrowser-desktop](../../tools/vietbrowser-desktop/README.md)), Claude Code trên máy của bạn (ví dụ máy Mac) có thể điều khiển nó:

```sh
claude mcp add vietbrowser -- docker exec -i <container> /opt/vietbrowser/vietbrowser-agent-mcp
```

Thay `<container>` bằng tên hoặc mã của container (`docker ps`). Kết nối giữa chương trình và trình duyệt chỉ nằm trong container.

## Cho phép kết nối

Mỗi lần Claude Code kết nối, cửa sổ hỏi **Claude Code trên máy này muốn điều khiển VietBrowser**: "Claude chỉ làm việc trong nhóm tab tên “Claude” và sẽ hỏi trước khi dùng mỗi trang web. Bạn có thể dừng bất cứ lúc nào bằng nút “Dừng”."

- **Cho phép** bắt đầu một phiên. **Từ chối** không nhận kết nối này; Claude Code có thể xin lại sau.
- Mỗi lúc chỉ có một phiên. Kết nối khác trong lúc đang có phiên bị từ chối mà không hỏi.
- Trước khi bạn cho phép, Claude Code chỉ xem được danh sách công cụ, chưa dùng được công cụ nào.

## Nhóm tab "Claude"

- Claude mở tab của mình trong nhóm tên "Claude". Claude chỉ thấy và dùng được các tab trong nhóm đó. Các tab khác của bạn, và nội dung trong đó, vẫn riêng tư.
- Nếu bạn kéo một tab ra khỏi nhóm, Claude không dùng được tab đó nữa. Nếu bạn kéo một tab của mình vào nhóm, Claude dùng được tab đó.
- Mỗi tab của Claude có thanh "Claude đang điều khiển tab này", kèm nút **Dừng**. Không đóng được thanh này khi phiên còn chạy.
- Khi đang có phiên, nút Tiện ích AI trên thanh công cụ đổi sang màu nhấn, và chú thích của nút ghi "Claude đang điều khiển trình duyệt".

## Trang web

- Lần đầu Claude muốn dùng một trang web trong phiên, tab hỏi **Cho phép Claude đọc và thao tác trên <trang> trong phiên này?** Không có gì từ trang đó (tiêu đề, nội dung hay hình ảnh) đến được Claude trước khi bạn trả lời.
- Câu trả lời có hiệu lực đến hết phiên. Phiên sau sẽ hỏi lại.
- Bảng liệt kê **Trang web được phép trong phiên này**.

## Xác nhận

Tab hỏi bạn trước khi:
- **gửi biểu mẫu**: "Claude muốn gửi biểu mẫu tới <trang>. Cho phép?" Không có gì đến được trang web trước khi bạn cho phép;
- **tải tệp xuống**: "Claude muốn tải tệp xuống từ <trang>. Cho phép?" Nếu bạn từ chối, thư mục tải xuống không còn tệp nào.

## Khi Claude cần bạn

Khi cần đăng nhập, giải CAPTCHA, chọn tệp hay thanh toán, Claude giao tab cho bạn. Thanh hiện "Claude nhờ bạn: <lời nhắn của Claude>", kèm nút **Tiếp tục** và **Dừng**.

- Bạn tự làm việc cần làm trong tab, rồi nhấn **Tiếp tục**. Trong lúc đó Claude không làm gì.
- VietBrowser không bao giờ điền CAPTCHA hay đăng nhập thay cho Claude.

## Dừng

Một trong các cách sau kết thúc phiên ngay lập tức:
- nút **Dừng** trên thanh của bất kỳ tab nào của Claude;
- nút **Dừng** trong mục của bảng ("Dừng phiên của Claude");
- tắt **Claude điều khiển trình duyệt** trong Cài đặt hoặc trong bảng;
- đóng cửa sổ.

Các tab vẫn giữ nguyên, để bạn xem Claude đã làm gì. Dùng bàn phím: nhấn **F6** cho đến khi con trỏ đến thanh, rồi **Tab** đến nút **Dừng**, và nhấn **Enter**.

## Những gì bị chặn, và vì sao

Một số việc quá rủi ro để giao cho AI, vì một sai sót có thể mất tiền hoặc mất tài khoản, hoặc vì một trang web có thể đánh lừa nó. Claude không thể:

- mở **ngân hàng, ví điện tử, dịch vụ thanh toán và sàn tiền mã hoá** (ví dụ Vietcombank, BIDV, MoMo, VNPay, ZaloPay, PayPal). Trình duyệt từ chối trước khi có yêu cầu nào đến được các trang này, kể cả sau khi bị chuyển hướng;
- mở trang của trình duyệt (`vietbrowser://`), tệp trên máy, hay trang lỗi và trang cảnh báo;
- đọc hoặc gõ vào **ô mật khẩu** và **ô thẻ thanh toán**. Giá trị của các ô này bị bỏ ra khỏi những gì Claude đọc;
- thao tác bên trong khung **CAPTCHA**;
- chạy mã (script) trên trang, hay chọn tệp để tải lên. Chỉ có một bộ thao tác cố định: mở, đọc, nhấn, gõ, bấm phím, cuộn, chọn trong danh sách, chờ và giao cho bạn;
- dùng tab ngoài nhóm "Claude", hay tab của cửa sổ ẩn danh và cửa sổ khách.

## Thao tác do mã của trang gửi đi không được hỏi

Trình duyệt hỏi trước khi một biểu mẫu được **gửi bằng cách chuyển trang**, như phần lớn biểu mẫu. Một số trang web lại gửi những gì bạn gõ bằng mã riêng của họ, chạy ngầm, ví dụ khi Claude gõ vào một ô hay nhấn một nút. Trình duyệt không phân biệt được các yêu cầu đó với hoạt động khác của trang, nên không hỏi. Chỉ cho phép những trang web mà bạn chấp nhận để Claude thao tác, và theo dõi những gì Claude làm.

## Nội dung trang có thể chứa lời "ra lệnh" cho AI

Một trang web có thể chèn những câu nhằm "ra lệnh" cho AI, đôi khi giấu ở chỗ bạn không nhìn thấy. VietBrowser đánh dấu mọi thứ Claude đọc từ trang là do trang web viết, không phải do bạn. Dù vậy, Claude vẫn có thể bị đánh lừa. Nếu Claude làm điều bạn không yêu cầu, hãy nhấn **Dừng**.

## Khác gì với gỡ lỗi từ xa (vietbrowser://inspect)

Tính năng gỡ lỗi từ xa của Chromium (`--remote-debugging-port`, hoặc trang `vietbrowser://inspect`) trao cho một chương trình **toàn quyền với cả trình duyệt**: mọi tab, cookie, dữ liệu đã lưu và mã chạy trên trang, không hỏi bạn, qua một cổng mạng. Một số công cụ AI yêu cầu bạn bật nó. **Đừng bật nó cho Claude.**

Kết nối của VietBrowser thì khác:
- đó là một kênh cục bộ mà chỉ tài khoản người dùng của bạn trên máy này mở được, không có cổng mạng;
- bạn cho phép từng kết nối và từng trang web;
- Claude chỉ có các thao tác nêu trên, chỉ trong nhóm "Claude", và quy tắc của trình duyệt áp dụng cho tất cả.

## VietBrowser gửi đi những gì

- VietBrowser không gửi gì cho Anthropic. Claude Code gửi những gì Claude đọc được (nội dung trang, hình chụp các tab) cho Anthropic, theo gói dịch vụ của bạn và điều khoản của họ. Claude in Chrome cũng làm như vậy, từ bên trong trình duyệt.
- Khi cài đặt đang bật mà không có phiên nào, VietBrowser không mở kết nối internet mới nào.
- Khi không dùng, hãy tắt cài đặt.
