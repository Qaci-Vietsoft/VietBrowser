# TextField

Ô nhập cao 48px, nền `vs-bg`, viền 1px `vs-border`, bo `r-sm`; nhãn `label` 700 đứng trên.

- Áp cho `input` (email, password, text, tel, number, url, date, search), `select`, `textarea` (cao tối thiểu 120px).
- Hover: viền `vs-secondary`. Focus: viền `vs-primary` và vòng 3px `vs-primary` 25%.
- Lỗi: `.field-msg.error` ngay dưới ô, có dấu "!" tròn đỏ; nối bằng `aria-describedby` và đặt `aria-invalid`.
- Gợi ý: `.field-msg.info`. Placeholder chỉ là ví dụ, không thay nhãn.
- Ô tìm có icon: bọc trong `.search-field`.
- Viền 1px chỉ đạt 1,32:1 (xem token `vs-border`).
