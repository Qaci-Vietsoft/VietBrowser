# AppCard

Thẻ ứng dụng của Store và trang chủ (`templates/app_card.html`): bìa nhuộm màu app, icon nổi, tên, nhà phát triển, mô tả hai dòng, tag, chân "Xem app ↗".

- Truyền màu app qua biến `--tint` trên `.acard` (mặc định `vs-primary`). Bìa, tag giá và hover đều trộn từ `--tint`, nên chỉ cần một màu.
- Icon: SVG của app trong `.app-logo--svg`, hoặc ảnh `.app-logo`, hoặc chữ cái `.app-logo.mono` với nền `--tint`.
- Lưới: `ul.acards` (ô tối thiểu 260px, cách 24px). Cả thẻ là một link.
- `.acard--open` là ô viền đứt mời đăng app; `.acard--soon` cho app sắp ra mắt.
- Màu bìa là màu thương hiệu của app, không phải logo cổng thanh toán hay thương hiệu khác.
