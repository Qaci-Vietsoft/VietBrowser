# Trustbar

Dải cam kết bảo mật dưới ô tìm kiếm của hero: tiêu đề nhỏ có icon khiên `vs-ok-fg`, rồi ba số liệu lớn (800, `vs-heading`) kèm chú thích `vs-muted-fg`.

- Viền trên `vs-border` tách khỏi phần trên; ba cột đều nhau, căn giữa (màn rộng: căn trái theo hero).
- Số liệu lấy từ i18n (`home.stat_sign`, `home.scan_fig`, `home.revoke_fig`…) và phải khớp điều hệ thống thật sự làm: ký TUF, quét lại định kỳ, thu hồi. Không đưa số chưa có nguồn.
- Lớp `.trust`/`.trust__item` trong base.html hiện không template nào dùng; dùng Trustbar.
