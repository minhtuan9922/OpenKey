# Một bộ gõ Fcitx5 "OpenKey" — beta.2~alpha.8 (addon 0.2.52)

Từ addon 0.2.52 gói chỉ cài **một** input method Fcitx5: `openkey` (tên hiển thị
"OpenKey", ngôn ngữ `vi`). Telex, VNI, Simple Telex 1 và Simple Telex 2 không còn
là bốn bộ gõ riêng (`openkey-telex`, `openkey-vni`, `openkey-simple-telex1`,
`openkey-simple-telex2`) mà là cài đặt `InputType` của addon:

```ini
# ~/.config/fcitx5/conf/openkey.conf
InputType=Telex   # Telex | VNI | SimpleTelex1 | SimpleTelex2 (mặc định Telex)
```

## Đổi kiểu gõ

- **Menu biểu tượng Fcitx5** (tray/AppIndicator hoặc kimpanel): khi OpenKey đang
  bật, menu có mục kiểu gõ (hiện tên kiểu hiện tại, ví dụ `Telex`) với 4 lựa chọn
  có dấu chọn, và mục chế độ nhập (`Preedit`, `Direct`, `CommitOnly`,
  `NativeDirect`). Nhãn bộ gõ trên thanh là `T`, `N`, `S1`, `S2`.
- **Menu tray của OpenKey** (`openkey-service --run-tray`): các mục Telex/VNI/
  Simple Telex 1/2 ghi `InputType` qua `SetConfig` rồi bật `openkey`.
- **OpenKey Settings → Chọn bộ gõ**: danh sách vẫn là Telex/VNI/Simple Telex/
  Tiếng Anh; chọn kiểu Việt sẽ ghi `InputType` rồi bật `openkey`.
- **fcitx5-configtool** → Add-ons/Input Method → OpenKey → *Kiểu gõ / Typing method*.

Đổi kiểu gõ áp dụng ngay. Từ đang gõ dở được kết thúc sạch trước: Preedit
commit đúng chữ đang hiện một lần, Direct/NativeDirect giữ nguyên chữ đã có
trong ứng dụng; chữ sau đó dùng kiểu mới. Lựa chọn được lưu bằng ghi nguyên tử.
Giá trị không hợp lệ bị bỏ qua, không làm đổi kiểu đang dùng.

## Ghi nhớ theo ứng dụng

Bảng nhớ vẫn dùng các giá trị cũ làm *token*: `keyboard-us`, `openkey-telex`,
`openkey-vni`, `openkey-simple-telex1`, `openkey-simple-telex2`. File nhớ, JSON
sao lưu và giao diện quản lý cũ vẫn hợp lệ. Khi `openkey` đang bật, addon nhớ
token của kiểu gõ hiện tại; khi focus lại ứng dụng, addon đặt `InputType` rồi bật
`openkey` (chỉ khi `openkey` có trong nhóm; không bao giờ thêm bộ gõ vào nhóm).
Chọn kiểu gõ từ menu là lựa chọn mới của ứng dụng đang focus — kể cả khi menu
panel làm ứng dụng mất focus trước, lựa chọn được gán cho ứng dụng vừa dùng.
Khôi phục theo bảng nhớ không bị coi là lựa chọn mới.

Kiểu gõ là cài đặt chung: không bật ghi nhớ theo ứng dụng thì mọi ứng dụng dùng
cùng một kiểu (trước đây mỗi context có thể giữ một bộ gõ Telex/VNI riêng).

## Nâng cấp từ bản có 4 bộ gõ

Gói không có maintainer script và addon không sửa profile Fcitx5. Sau khi cài:

1. `fcitx5-configtool` → Input Method: xóa các mục OpenKey Telex/VNI/Simple
   Telex cũ (nếu còn hiện) và **Add → OpenKey** (bỏ *Only Show Current Language*
   nếu không thấy).
2. Khởi động lại Fcitx5 (`fcitx5 -r`) hoặc đăng xuất/đăng nhập.

Fcitx5 tự bỏ các tên bộ gõ không còn descriptor. Nếu tự giữ lại descriptor cũ
bằng tay, addon vẫn chạy nó với kiểu cố định như trước, nhưng không khuyến nghị.

## Giới hạn

- Menu Fcitx5 trên GNOME cần extension AppIndicator (Ubuntu có sẵn
  `ubuntu-appindicators@ubuntu.com`) hoặc Input Method Panel (kimpanel).
- Mục chế độ nhập hiện giá trị chung `InputStyle`; quy tắc theo ứng dụng
  (`ApplicationRules`) vẫn ưu tiên hơn cho ứng dụng có quy tắc.
- Tiện ích thử nghiệm `tools/vscode-terminal-english` nhận `openkey` là OpenKey.
