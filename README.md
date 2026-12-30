<p align="center">
  <img src="docs/images/hero-banner.jpg" alt="Clipboard Security Guard Banner" width="100%" />
</p>

# Clipboard Security Guard

**Clipboard Security Guard** là công cụ bảo vệ Clipboard siêu gọn nhẹ (kiểu **UniKey**) chạy **100% nội bộ trên Windows**, thiết kế tối giản cho người dùng phổ thông. Mỗi khi bạn sao chép văn bản có chứa mật khẩu, khóa bí mật, email hoặc từ khóa/IP nội bộ cần bảo vệ, ứng dụng sẽ lập tức giữ tạm clipboard và hiện cảnh báo rõ ràng để bạn bấm **Che thông tin (`***`)** chỉ với 1 click hoặc **Giữ nguyên** toàn bộ định dạng gốc.

---

## Giao diện ứng dụng

### Cửa sổ chính gọn nhẹ kiểu UniKey (Hỗ trợ Sáng / Tối)
Toàn bộ thao tác nằm gọn trên 1 màn hình duy nhất — GIF chú chó Husky hiển thị trạng thái Bật/Tắt, công tắc gạt Bật/Tắt, 2 công tắc **Mở cùng Windows** & **Sáng / Tối** ở đáy, 2 ô tích dễ hiểu và ô nhập **Từ khóa cần bảo vệ** tự động lưu ngay khi gõ:

<p align="center">
  <img src="docs/images/main-window-preview.jpg" alt="Giao diện chính Clipboard Security Guard" width="82%" />
</p>

### Hộp thoại cảnh báo bảo mật (Khóa dán trước khi xác nhận)
Ngay khi phát hiện dữ liệu nhạy cảm, ứng dụng khóa tạm clipboard để tránh lỡ tay dán nhầm, liệt kê rõ từng nhóm phát hiện (đã che gọn phần nhạy cảm) và cho bạn chọn **Giữ nguyên** hoặc **Che thông tin**:

<p align="center">
  <img src="docs/images/alert-dialog-preview.jpg" alt="Hộp thoại cảnh báo bảo mật" width="80%" />
</p>

---

## Tính năng nổi bật

- **100% cục bộ & riêng tư:** Chạy hoàn toàn offline trên máy tính của bạn. Không gửi dữ liệu ra mạng, không ghi log, không lưu lịch sử clipboard ra ổ cứng. Mọi bộ đệm tạm trong RAM đều được xóa sạch bằng `SecureZeroMemory` ngay sau khi bạn xác nhận.
- **Giao diện siêu gọn cho người dùng phổ thông:**
  - **Cột trái:** GIF Husky theo 2 trạng thái **Bật** (`status/on.gif`) và **Tắt** (`status/off.gif`), công tắc **Bật / Tắt** mượt mà, cùng 3 công tắc ở đáy: **Che toàn bộ / Che 1 phần**, **Mở cùng Windows** (có icon Windows khi bật), và **Sáng / Tối** (có icon mặt trời / mặt trăng ngay trong switch).
  - **Cột phải (tỉ lệ 1 : 2):** 2 ô tích gọn gàng (**Khóa bí mật & Mật khẩu**, **Địa chỉ Email**) ở trên và ô nhập cao **Từ khóa cần bảo vệ** ở dưới (hỗ trợ từ khóa thường, ký tự đại diện `*`, tiền tố IP và dải CIDR — tự động lưu ngay khi gõ).
- **Khóa Clipboard an toàn & Che bằng `***` chỉ với 1 click:**
  - Hoạt động với mọi cách dán (`Ctrl+V`, chuột phải → Dán, `Win+V`) mà không cần cài keyboard hook.
  - **Khóa tạm clipboard trước khi xác nhận** nên không thể lỡ tay dán lộ khi hộp thoại đang mở; nếu bạn copy nội dung mới trong lúc hộp thoại đang mở, cảnh báo tự động cập nhật theo lần copy mới nhất (hoặc tự đóng nếu nội dung mới an toàn).
  - **2 kiểu che linh hoạt:**
    - **Che toàn bộ (`***`):** Thay hoàn toàn nội dung nhạy cảm bằng `***`.
    - **Che 1 phần:** Giữ lại nhận diện tối thiểu mà vẫn bảo mật (vd: `API_KEY=sk-****1234`, `cu****@c****.vn`, `192.***.***.50`, hỗ trợ chuẩn UTF-8 Tiếng Việt; Private Key luôn che toàn bộ `***`).
  - **Giữ nguyên định dạng (Excel, Word, Outlook, Web…):**
    - Bấm **Che thông tin**: tự động thay đúng các đoạn nhạy cảm bằng `***` trên cả văn bản thuần lẫn `HTML Format` (giữ màu nền, viền, chữ in đậm, bố cục bảng lên tới 32 MB HTML).
    - Bấm **Giữ nguyên**: khôi phục nguyên vẹn toàn bộ định dạng gốc trên clipboard (màu sắc, viền, công thức Excel, định dạng văn bản, tối đa 64 MB RAM tạm).
  - Tự động bỏ qua ảnh, tệp tin và văn bản quá lớn (> 4 MB) để không làm gián đoạn công việc.
- **Icon khay hệ thống (Taskbar) kiểu UniKey:**
  - **1 click:** Bật / Tắt nhanh (đổi ngay giữa icon khiên xanh có Husky và icon khiên xám trơn).
  - **Double-click:** Mở cửa sổ chính.
  - Bấm dấu `×` sẽ thu gọn êm xuống khay hệ thống.

---

## Hướng dẫn sử dụng

1. Tải bản portable (`ClipboardSecurityGuard-v1.0.2-win64.zip`) tại mục [Releases](https://github.com/Daylight2k/ClipboardSecurityGuard/releases) và giải nén vào bất kỳ thư mục nào.
2. Mở **`ClipboardSecurityGuard.exe`**.
3. Gạt công tắc sang **Đang bật**, tích chọn các mục cần kiểm tra và nhập thêm **Từ khóa cần bảo vệ** nếu muốn (mỗi dòng 1 mục, ví dụ `10.1*`, `192.168.1.*`, `10.0.0.0/8`, `ma-noi-bo*`).
4. Copy nội dung như bình thường — khi có thông tin nhạy cảm, bấm **Che thông tin** để thay phần nhạy cảm bằng `***` rồi dán an toàn, hoặc bấm **Giữ nguyên** để giữ lại bản gốc.
