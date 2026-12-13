# VietShield: lá chắn bảo vệ người dùng của VietBrowser

*Bản nháp, 11/12/2026. Ở mỗi ô "Quyết định", chủ dự án điền câu trả lời vào dòng "Trả lời".*

## 1. Tổng quan về VietBrowser

VietBrowser là trình duyệt web cho người dùng Việt Nam, chạy trên Windows và macOS.

- **Nền tảng:** xây dựng trên Chromium, cùng lõi với Chrome, Edge, Brave và Cốc Cốc. Trang web chạy giống Chrome, và VietBrowser nhận các bản vá bảo mật của Chromium.
- **Ngôn ngữ và giao diện:** tiếng Việt và tiếng Anh, với giao diện riêng theo nhận diện VietSoft.
- **Không phụ thuộc Google:** các dịch vụ gửi dữ liệu về Google (đồng bộ, thống kê sử dụng, kiểm tra trang lừa đảo của Google...) được tắt hoặc thay bằng máy chủ của VietBrowser.
- **Minh bạch:** công bố danh sách mọi máy chủ mà trình duyệt kết nối tới, và một bảng điểm bảo mật được kiểm trước mỗi bản phát hành.
- **Trọng tâm:** an toàn cho người dùng là ưu tiên số một.

## 2. VietShield là gì

VietShield là tên chung cho các lớp bảo vệ người dùng trong VietBrowser.

- **Bật sẵn:** người dùng không phải cài đặt gì.
- **Một chỗ để xem:** biểu tượng khiên trên thanh địa chỉ. Bấm vào để xem VietShield đã chặn gì trên trang đang mở, và tắt bảo vệ cho riêng trang đó nếu trang bị lỗi.

| # | Vấn đề người dùng gặp | Giải pháp của VietShield |
|---|---|---|
| 1 | Trang lừa đảo, giả mạo ngân hàng | Cảnh báo trước khi mở trang |
| 2 | Tên miền nhái trang thật | Cảnh báo tên miền gần giống |
| 3 | Tệp tải về chứa mã độc | Cảnh báo tệp nguy hiểm |
| 4 | Mật khẩu đã bị lộ | Kiểm tra mật khẩu bị lộ |
| 5 | Bị theo dõi khi lướt web | Chặn trình theo dõi |
| 6 | Kết nối không mã hóa | Tự chuyển sang HTTPS |
| 7 | Bị đánh cắp phiên đăng nhập | Khóa dữ liệu đăng nhập vào máy |

> **Quyết định 1:** Dùng tên "VietShield" và biểu tượng khiên trên thanh địa chỉ, hay chọn tên và cách hiển thị khác?
>
> **Trả lời:** ___________________

## 3. Từng vấn đề và giải pháp

### 3.1 Trang web lừa đảo, giả mạo ngân hàng

**Vấn đề:** kẻ gian gửi tin nhắn kèm đường link tới trang giả mạo ngân hàng, ví điện tử hoặc cơ quan nhà nước, để lấy mật khẩu và mã OTP.

**Ví dụ:** tin nhắn "Tài khoản của quý khách bị tạm khóa, vui lòng xác minh tại đường link sau". Trang mở ra giống hệt trang ngân hàng, và người dùng nhập tên đăng nhập, mật khẩu, OTP.

**Giải pháp có thể:**

Với các giải pháp 1, 2, 3, 6 và 7, máy chủ VietBrowser gom danh sách trang lừa đảo và đổi thành mã băm. Trình duyệt tải danh sách về và so sánh ngay trên máy, cập nhật ít nhất mỗi 60 phút. Khi trùng, trình duyệt hiện trang cảnh báo bằng tiếng Việt, kèm nút "Báo nhầm".

**1. Máy chủ VietBrowser, dùng nguồn quốc tế miễn phí (PhishTank, CERT Polska)**

- **Ưu điểm:**
  - Không mất phí dữ liệu.
  - Không gửi gì cho Google; địa chỉ trang web không rời máy.
- **Nhược điểm:**
  - PhishTank đã ngừng nhận đăng ký mới và chỉ cập nhật mỗi giờ.
  - CERT Polska chủ yếu nhắm người dùng Ba Lan, ít trang lừa người Việt.
  - Trang lừa đảo vừa xuất hiện có thể lọt trong tối đa 60 phút.

**2. Máy chủ VietBrowser, dùng nguồn quốc tế trả phí (OpenPhish, Netcraft, APWG)**

- **Ưu điểm:**
  - Cập nhật khoảng mỗi 5 phút, phủ rộng nhiều kiểu lừa đảo.
  - Netcraft cho biết họ đã cung cấp dữ liệu cho chương trình chống lừa đảo của các trình duyệt.
- **Nhược điểm:**
  - Có phí: APWG từ 7.500 đến 15.000 USD mỗi năm; OpenPhish và Netcraft không công bố giá.
  - Cần hợp đồng cho phép dùng dữ liệu trong trình duyệt.

**3. Máy chủ VietBrowser, dùng nguồn Việt Nam (NCSC tinnhiemmang.vn, ChongLuaDao)**

- **Ưu điểm:**
  - Tập trung vào trang lừa người Việt; danh sách của NCSC có hơn 125.000 mục.
  - Người dùng trong nước tin tưởng.
- **Nhược điểm:**
  - Chưa có giao diện lấy dữ liệu (API) hay điều khoản dùng lại công khai, nên phải xin thỏa thuận.
  - NCSC thuộc cơ quan nhà nước, thủ tục có thể lâu và có thể cần pháp nhân tại Việt Nam.

**4. Google Web Risk (trả phí), qua máy chủ VietBrowser**

- **Ưu điểm:**
  - Dữ liệu toàn cầu chất lượng cao, cùng nguồn với Google.
  - Trình duyệt vẫn chỉ nói chuyện với máy chủ VietBrowser.
- **Nhược điểm:**
  - 50 USD cho mỗi 1.000 lần tra cứu; trên 100.000 lần mỗi tháng phải liên hệ Google để báo giá.
  - Chưa rõ Google có cho phát lại danh sách tới trình duyệt của mình không; cần Google xác nhận bằng văn bản.
  - Cảnh báo lấy từ dữ liệu Google phải ghi "Advisory provided by Google".

**5. Google Safe Browsing trực tiếp, như Chrome**

- **Ưu điểm:**
  - Ít công nhất, Chromium đã làm sẵn.
  - Có thể kiểm tra theo thời gian thực như Chrome.
- **Nhược điểm:**
  - Chỉ miễn phí cho mục đích phi thương mại; trình duyệt thương mại cần thỏa thuận riêng với Google, chưa có cách hay giá công khai.
  - Gửi dữ liệu duyệt web (dạng mã băm) cho Google, trái mục tiêu không phụ thuộc Google.
  - Không thêm được dữ liệu Việt Nam.

**6. Kết hợp: máy chủ VietBrowser gộp nhiều nguồn (ví dụ 1 và 3, thêm 2 hoặc 4 khi có ngân sách)**

- **Ưu điểm:**
  - Phủ cả trang lừa đảo quốc tế lẫn trang lừa người Việt.
  - Không phụ thuộc một nguồn duy nhất; bắt đầu với chi phí thấp, thêm nguồn sau.
- **Nhược điểm:**
  - Phức tạp hơn: phải ghi nguồn cho từng mục, và mỗi nguồn có điều khoản riêng.
  - Phải vận hành và theo dõi máy chủ.

**7. Người dùng tự báo trang lừa đảo, VietBrowser xét duyệt**

- **Ưu điểm:**
  - Không mất phí dữ liệu, không vướng điều khoản của bên khác.
  - Bắt sớm các trang lừa người Việt mà nguồn quốc tế chưa có.
- **Nhược điểm:**
  - Chậm, và cần người xét duyệt thường xuyên.
  - Lúc đầu có ít dữ liệu; chỉ nên dùng để bổ sung.

> **Quyết định 2:** Chọn giải pháp nào (có thể chọn nhiều)? Nói gọn: dùng máy chủ VietBrowser (1, 2, 3, 6, 7) hay dùng máy chủ Google (4, 5)? *(Gợi ý: 6, gồm 1 và 3, cộng 7; chi phí thấp ở giai đoạn đầu.)*
>
> **Trả lời:** ___________________

> **Quyết định 3:** Ngân sách mỗi tháng cho dữ liệu lừa đảo là bao nhiêu?
>
> **Trả lời:** ___________________

> **Quyết định 4:** Khi người dùng bấm "Báo nhầm": (a) VietBrowser tự xem xét rồi gỡ trang khỏi danh sách; (b) chuyển cho nguồn dữ liệu đã đưa trang vào danh sách; hay (c) làm cả hai?
>
> **Trả lời:** ___________________

### 3.2 Tên miền nhái trang thật

**Vấn đề:** tên miền nhìn gần giống trang thật, nên người dùng không nhận ra.

**Ví dụ:**

- `vietcornbank[.]com`: chữ "rn" giả làm chữ "m".
- Tên miền dùng chữ "а" của bảng chữ cái Nga, trông giống hệt chữ "a".
- Tên miền ghép thêm chữ, kiểu `tenthuonghieu-khuyenmai[.]com`.

**Giải pháp có thể:**

**1. Giữ danh sách mặc định của Chromium, không làm gì thêm**

- **Ưu điểm:** không tốn công.
- **Nhược điểm:** danh sách của Chromium chủ yếu gồm các trang phổ biến trên thế giới, nên có thể thiếu nhiều ngân hàng, ví điện tử Việt Nam và bỏ sót trang nhái của chúng.

**2. Thêm danh sách tên miền thật của Việt Nam vào trình duyệt**

Khi người dùng vào tên miền gần giống một tên trong danh sách, trình duyệt hiện cảnh báo "Có phải bạn muốn vào ...?".

- **Ưu điểm:**
  - Chạy hoàn toàn trên máy, không gửi dữ liệu đi đâu.
  - Bắt được cả trang nhái mới tinh, chưa ai báo cáo.
  - Dùng cơ chế có sẵn của Chromium.
- **Nhược điểm:**
  - Danh sách chỉ được cập nhật khi có bản trình duyệt mới.
  - Phải duy trì danh sách tên miền thật.
  - Có thể cảnh báo nhầm với trang hợp pháp có tên gần giống.

**3. Phát danh sách tên miền thật từ máy chủ VietBrowser**

- **Ưu điểm:** cập nhật nhanh, không cần chờ bản trình duyệt mới (ví dụ thêm một ngân hàng mới trong ngày).
- **Nhược điểm:**
  - Phải viết thêm phần tải và đọc danh sách, vì Chromium không có sẵn cho danh sách này.
  - Thêm việc cho máy chủ.

**4. Đưa các tên miền nhái đã phát hiện vào danh sách lừa đảo (mục 3.1)**

- **Ưu điểm:** không phải làm thêm gì trong trình duyệt.
- **Nhược điểm:** chỉ chặn được sau khi có người phát hiện và báo cáo; trang nhái hoàn toàn mới sẽ lọt.

> **Quyết định 5:** Chọn giải pháp nào (có thể chọn nhiều)? *(Gợi ý: 2, kèm 4.)*
>
> **Trả lời:** ___________________

> **Quyết định 6:** Danh sách tên miền thật gồm những trang nào: chỉ ngân hàng và ví điện tử, thêm cổng dịch vụ công, hay thêm cả các sàn thương mại điện tử lớn?
>
> **Trả lời:** ___________________

### 3.3 Tệp tải về chứa mã độc

**Vấn đề:** người dùng tải phần mềm giả hoặc phần mềm bẻ khóa có chứa mã độc. Mã độc đánh cắp mật khẩu, tài khoản ngân hàng và tài khoản mạng xã hội.

**Ví dụ:** tải "bản cập nhật" giả của một ứng dụng nhắn tin quen thuộc, hoặc tệp "hóa đơn.exe" gửi qua email.

**Giải pháp có thể:**

**1. Kiểm tra nơi tải tệp với danh sách mã độc từ máy chủ VietBrowser**

Dùng cùng máy chủ với mục 3.1, thêm nguồn chuyên về mã độc như URLhaus.

- **Ưu điểm:**
  - Không gửi tệp của người dùng lên máy chủ.
  - Dùng cơ chế có sẵn của Chromium.
- **Nhược điểm:**
  - Chỉ bắt được mã độc đã có trong danh sách.
  - URLhaus có thể thu phí khi dùng cho mục đích thương mại.

**2. Gửi thông tin từng tệp (mã băm, trang tải về) lên máy chủ để kiểm tra, như Chrome làm với Google**

- **Ưu điểm:** bắt được tệp nguy hiểm mới hơn danh sách.
- **Nhược điểm:**
  - Gửi dữ liệu của người dùng lên máy chủ.
  - Cần dịch vụ phân tích tệp, chi phí cao.

**3. Cảnh báo theo loại tệp (.exe, .msi, .apk, .scr...)**

- **Ưu điểm:** không cần máy chủ, Chromium có sẵn.
- **Nhược điểm:** cảnh báo cả tệp an toàn, nên người dùng dễ quen tay bấm bỏ qua.

**4. Dựa vào phần mềm diệt virus của hệ điều hành (Microsoft Defender trên Windows, lớp kiểm tra của macOS)**

- **Ưu điểm:**
  - Quét được nội dung tệp.
  - Miễn phí, có sẵn trên máy.
- **Nhược điểm:** tùy vào cấu hình máy người dùng; VietBrowser không kiểm soát được.

> **Quyết định 7:** Chọn giải pháp nào (có thể chọn nhiều)? *(Gợi ý: 1, 3 và 4.)*
>
> **Trả lời:** ___________________

> **Quyết định 8:** Với tệp nguy hiểm: chặn hẳn, hay cảnh báo rồi cho người dùng tự chọn giữ lại?
>
> **Trả lời:** ___________________

### 3.4 Mật khẩu đã bị lộ

**Vấn đề:** người dùng dùng một mật khẩu cho nhiều trang. Khi một trang bị lộ dữ liệu, kẻ gian thử mật khẩu đó ở email, ngân hàng và mạng xã hội.

**Ví dụ:** mật khẩu dùng ở một diễn đàn nhỏ bị lộ, và vài tuần sau tài khoản email dùng chung mật khẩu đó bị chiếm.

**Giải pháp có thể:**

Khi người dùng đăng nhập hoặc lưu mật khẩu, trình duyệt kiểm tra mật khẩu đó có trong dữ liệu đã bị lộ không, và khuyên đổi nếu có. Với các giải pháp 1, 2 và 3, mật khẩu không rời máy: trình duyệt chỉ gửi 5 ký tự đầu của mã băm, và việc so sánh làm trên máy.

**1. Hỏi dịch vụ Pwned Passwords qua máy chủ VietBrowser**

- **Ưu điểm:**
  - Miễn phí, không cần khóa, được phép dùng trong sản phẩm thương mại.
  - Ít công; máy chủ lưu tạm kết quả để trả lời nhanh hơn.
- **Nhược điểm:**
  - Phụ thuộc một dịch vụ bên ngoài.
  - Điều khoản "không xây dịch vụ tương tự" còn một điểm nhỏ chưa rõ.

**2. Tự lưu toàn bộ dữ liệu Pwned Passwords trên máy chủ VietBrowser**

- **Ưu điểm:** không phụ thuộc dịch vụ bên ngoài khi chạy.
- **Nhược điểm:**
  - Dữ liệu khoảng 80 đến 100 GB, và phải tải phần mới thường xuyên.
  - Gần với điều khoản "không xây dịch vụ tương tự" hơn giải pháp 1.

**3. Trình duyệt hỏi thẳng Pwned Passwords, không qua máy chủ VietBrowser**

- **Ưu điểm:** không cần máy chủ VietBrowser.
- **Nhược điểm:**
  - Thêm một máy chủ bên ngoài vào danh sách kết nối, và bên đó thấy địa chỉ IP của người dùng.
  - Muốn đổi nguồn thì phải ra bản trình duyệt mới.

**4. Dùng dịch vụ kiểm tra mật khẩu của Google, như Chrome**

- **Ưu điểm:** có sẵn trong Chromium.
- **Nhược điểm:**
  - Gửi dữ liệu (đã mã hóa) cho Google, trái mục tiêu không phụ thuộc Google.
  - Trình duyệt không phải của Google cần Google cho phép dùng dịch vụ này.

> **Quyết định 9:** Chọn giải pháp nào? *(Gợi ý: 1 trước; thêm 2 sau nếu cần.)*
>
> **Trả lời:** ___________________

### 3.5 Bị theo dõi khi lướt web

**Vấn đề:** các công ty quảng cáo theo dõi người dùng qua nhiều trang web, ghép thành hồ sơ sở thích, rồi dùng hoặc bán hồ sơ đó.

**Ví dụ:** tìm "máy lọc không khí" trên một trang mua sắm, sau đó trang báo và mạng xã hội đều hiện quảng cáo máy lọc không khí.

**Giải pháp có thể:**

**1. Chặn cookie bên thứ ba theo mặc định**

Trình theo dõi không đặt được cookie đi theo người dùng qua các trang. Chromium tự xóa luôn cookie đặt qua các trang chuyển hướng trung gian.

- **Ưu điểm:**
  - Rất ít công, không cần máy chủ, không vướng giấy phép.
  - Brave đã làm như vậy theo mặc định.
- **Nhược điểm:**
  - Một số trang đăng nhập, thanh toán, video nhúng có thể lỗi.
  - Người dùng phải tự cho phép từng trang bị lỗi.

**2. Danh sách chặn trình theo dõi, dùng bộ lọc có sẵn của Chromium và danh sách EasyPrivacy**

- **Ưu điểm:**
  - Dùng mã và nút "Luôn cho phép" có sẵn của Chromium.
  - Chặn hiệu quả các trình theo dõi đã biết.
- **Nhược điểm:**
  - Cần máy chủ phát danh sách.
  - Giấy phép EasyPrivacy yêu cầu ghi nguồn và chia sẻ lại phần sửa đổi danh sách.
  - Chỉ chặn được yêu cầu mạng, không ẩn được phần tử trên trang.

**3. Danh sách chặn dùng thư viện adblock-rust, như Brave**

- **Ưu điểm:** đầy đủ nhất: chặn cả quảng cáo, ẩn phần tử trên trang, bắt được tên miền theo dõi đội lốt.
- **Nhược điểm:**
  - Bản vá lớn, thêm ngôn ngữ Rust vào dự án.
  - Khó theo kịp mỗi bản Chromium mới.
  - Vẫn cần máy chủ và giấy phép danh sách như giải pháp 2.

**4. Gợi ý người dùng cài tiện ích uBlock Origin Lite**

- **Ưu điểm:** không phải viết mã, không phải giữ danh sách.
- **Nhược điểm:**
  - Không bật sẵn; người dùng phải tự cài.
  - Phụ thuộc bên ngoài.

**5. Bỏ mã theo dõi trong liên kết (ví dụ `?fbclid=`, `?gclid=`)**

- **Ưu điểm:** ít làm lỗi trang.
- **Nhược điểm:**
  - Chromium chưa có, phải tự viết.
  - Chỉ bắt được các mã đã biết.

**6. Làm nhiễu "dấu vân tay" của máy (màn hình, phông chữ, đồ họa...)**

- **Ưu điểm:** chặn được kiểu theo dõi không cần cookie.
- **Nhược điểm:**
  - Phải sửa sâu trong lõi trình duyệt, rất tốn công.
  - Dễ làm lỗi trang, và khó giữ mỗi khi nâng bản Chromium.

**7. Gửi tín hiệu "không theo dõi" (GPC) tới mọi trang**

- **Ưu điểm:**
  - Chromium đã có sẵn (đang là tính năng thử nghiệm), gần như không tốn công.
  - Không làm lỗi trang.
- **Nhược điểm:** chỉ là lời đề nghị; trang web có thể làm ngơ.

> **Quyết định 10:** Chọn giải pháp nào (có thể chọn nhiều)? Nói gọn: làm sẵn trong trình duyệt (1, 2, 3, 5, 6, 7) hay chỉ gợi ý cài tiện ích (4)? *(Gợi ý: 1 và 7 trước vì ít công, không cần máy chủ; 2 sau.)*
>
> **Trả lời:** ___________________

> **Quyết định 11:** Nếu chọn giải pháp 2 hoặc 3: có chấp nhận điều kiện giấy phép của danh sách EasyPrivacy (ghi nguồn, chia sẻ lại phần sửa đổi danh sách) không?
>
> **Trả lời:** ___________________

### 3.6 Kết nối không mã hóa

**Vấn đề:** trang web dùng `http://` (không có chữ "s") không mã hóa dữ liệu. Trên Wi-Fi công cộng, người khác có thể xem hoặc sửa nội dung.

**Ví dụ:** đăng nhập một trang `http://` khi dùng Wi-Fi ở quán cà phê hay sân bay.

**Giải pháp có thể:**

**1. Tự thử `https://`; nếu không được thì lặng lẽ mở `http://` (cách Chrome làm từ năm 2023)**

- **Ưu điểm:** không làm phiền người dùng.
- **Nhược điểm:** người dùng không biết mình đang ở trang không mã hóa.

**2. Tự chuyển sang `https://`; hỏi trước khi mở trang chỉ có `http://`, trừ trang trong mạng nội bộ**

- **Ưu điểm:**
  - Cân bằng giữa an toàn và tiện lợi.
  - Không làm phiền khi vào bộ phát Wi-Fi, máy in hay trang nội bộ công ty.
- **Nhược điểm:** trang trong mạng nội bộ vẫn không được mã hóa và không có cảnh báo.

**3. Như giải pháp 2, nhưng hỏi với mọi trang, kể cả trang trong mạng nội bộ**

- **Ưu điểm:** an toàn nhất mà vẫn mở được trang.
- **Nhược điểm:** phiền với thiết bị và trang nội bộ; người dùng phải bấm thêm một bước mỗi lần.

**4. Chặn hẳn mọi trang `http://`**

- **Ưu điểm:** không trang nào không mã hóa lọt qua.
- **Nhược điểm:** nhiều trang cũ, máy in, bộ phát Wi-Fi sẽ không dùng được.

> **Quyết định 12:** Chọn giải pháp nào? *(Gợi ý: 2.)*
>
> **Trả lời:** ___________________

### 3.7 Bị đánh cắp phiên đăng nhập

**Vấn đề:** mã độc trên máy lấy cookie đăng nhập của trình duyệt. Kẻ gian dùng cookie đó để vào tài khoản mà không cần mật khẩu hay OTP.

**Ví dụ:** tài khoản mạng xã hội hoặc tài khoản quảng cáo bị chiếm dù đã bật xác thực hai bước.

**Giải pháp có thể:**

**1. Khóa dữ liệu trình duyệt vào chính ứng dụng VietBrowser (trên Windows là khóa gắn với ứng dụng, trên macOS là Keychain)**

- **Ưu điểm:**
  - Mã độc chạy dưới quyền người dùng thường khó đọc được cookie.
  - Có sẵn trong Chromium.
- **Nhược điểm:**
  - Mã độc có quyền quản trị vẫn có thể lấy được.
  - Trên Windows cần bộ cài đặt cho toàn máy, kèm một dịch vụ riêng.

**2. Gắn phiên đăng nhập với chip bảo mật của máy (DBSC)**

- **Ưu điểm:** cookie bị sao chép sang máy khác thì không dùng được, kể cả khi kẻ gian đã vượt qua xác thực hai bước.
- **Nhược điểm:**
  - Chỉ có tác dụng với trang web có hỗ trợ.
  - Cần máy có chip bảo mật; công nghệ còn mới.

**3. Xóa cookie khi đóng trình duyệt (người dùng tự bật)**

- **Ưu điểm:**
  - Rút ngắn thời gian cookie có thể bị lấy.
  - Có sẵn trong Chromium.
- **Nhược điểm:**
  - Người dùng phải đăng nhập lại mỗi lần mở trình duyệt.
  - Không chặn được mã độc đang chạy trong lúc dùng.

> **Quyết định 13:** Chọn giải pháp nào (có thể chọn nhiều)? Nếu chọn 2: bật sẵn cho mọi người dùng, hay cho thử nghiệm trước với một nhóm nhỏ? *(Gợi ý: 1 và 2, kèm 3 làm tùy chọn.)*
>
> **Trả lời:** ___________________

## 4. Máy chủ VietShield

Các mục 3.1, 3.3 và 3.4 dùng chung máy chủ bảo mật của VietBrowser.

### 4.1 Nơi đặt máy chủ

**Giải pháp có thể:**

**1. Đặt tại Việt Nam**

- **Ưu điểm:**
  - Nhanh với người dùng trong nước.
  - Có thể dễ đáp ứng quy định lưu dữ liệu tại Việt Nam (cần luật sư xác nhận).
- **Nhược điểm:** phải chọn được nhà cung cấp trong nước đáp ứng yêu cầu bảo mật và vận hành.

**2. Đặt ở nước ngoài, gần Việt Nam (ví dụ Singapore)**

- **Ưu điểm:** nhiều nhà cung cấp đám mây lớn, dễ mở rộng.
- **Nhược điểm:**
  - Có thể vướng quy định lưu dữ liệu tại Việt Nam.
  - Chậm hơn một chút với người dùng trong nước.

> **Quyết định 14:** Chọn giải pháp nào, và thuê nhà cung cấp nào?
>
> **Trả lời:** ___________________

### 4.2 Nhật ký máy chủ và địa chỉ IP

**Giải pháp có thể:**

**1. Không lưu địa chỉ IP của người dùng; nhật ký chỉ có số đếm và lỗi**

- **Ưu điểm:** riêng tư nhất, đúng cam kết với người dùng.
- **Nhược điểm:** có thể trái luật nếu máy chủ thuộc diện bắt buộc lưu nhật ký.

**2. Lưu địa chỉ IP ít nhất 12 tháng, theo Luật An ninh mạng 116/2025/QH15 và Nghị định 333/2026**

- **Ưu điểm:** đúng luật nếu máy chủ thuộc diện bắt buộc.
- **Nhược điểm:**
  - Phải giữ và bảo vệ dữ liệu nhạy cảm.
  - Trái cam kết riêng tư với người dùng.

> **Quyết định 15:** Chọn giải pháp nào? Câu này cần luật sư trả lời trước.
>
> **Trả lời:** ___________________
