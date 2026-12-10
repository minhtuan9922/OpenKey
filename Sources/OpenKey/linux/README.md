# OpenKey cho Linux — Fcitx5 proof-of-concept

Bản thử tiếp theo: **NativeDirect** (addon 0.2.39 / alpha.48, UI preview.8) cho
chữ hiện ngay bằng phím gốc, sửa dấu khi surrounding-text được xác nhận đầy đủ,
không tự fallback ô nổi. Thiếu hỗ trợ thì giữ nguyên phím gõ; chưa nghiệm thu
desktop/mọi ứng dụng. Alpha.38 thêm xử lý phần gợi ý đuôi được chọn trong ô URL
khi toàn bộ phần đã gõ khớp notification; alpha.37 còn đi raw ở các từ đó.
Từ beta.2~alpha.2 (addon 0.2.46), khi gợi ý đuôi còn được chọn, NativeDirect
không gửi lệnh xóa (Chrome trên Wayland bỏ lệnh đó nên `goo` → `goô`): phím
đi nguyên dạng, từ giữ raw và chỉ được sửa khi con trỏ không còn vùng chọn.
Từ beta.2~alpha.3 (addon 0.2.47), chữ Latin đổi dấu trong trường hợp đó hiện
kết quả ngay (`goo` → `gô`, `gooo` → `goo`): bộ gõ nuốt phím, gửi một BackSpace
(keycode 22) để Chrome xóa gợi ý, rồi chỉ sửa sau notification xác nhận đúng phần
đã gõ; không xác nhận trong 150 ms hoặc có phím kế thì commit phím raw.
Beta.2~alpha.5 (addon 0.2.49): trace alpha.4 cho thấy GNOME 50 không bao giờ
đưa phím forward tới Chrome, nên bỏ BackSpace forward. Thay bằng hai commit
thường: commit phần đuôi mới thay vùng chọn (`go|ogle.com` → `goô`), khi Chrome
báo đúng text đó với con trỏ không chọn thì xóa/commit tại con trỏ (`gô`).
Dòng `OpenKey Direct trace:` (DirectDiagnostics) chỉ ghi độ dài/vị trí và loại phím.
Beta.2~alpha.6 (addon 0.2.50): Chrome không gửi surrounding text sau Ctrl+L,
Ctrl+A, Delete, Backspace; chữ đầu của từ kế tiếp lấy notification sau phím đó
làm mốc (ký tự trước con trỏ phải đúng chữ vừa gõ) thay vì cache cũ.
Ô trong trang web đã được người dùng xác nhận trên alpha.36.
Xem [cài thử và giới hạn](../../../docs/UBUNTU_NATIVE_DIRECT.md).

Mới từ source: **CommitOnly** (addon 0.2.26 / alpha.35) giữ từ trong bảng bộ gõ,
gửi cả từ khi kết thúc; không gửi client preedit hoặc sửa chữ đã ghi. Đây là
thử nghiệm cho Ubuntu 26, chưa nghiệm thu desktop/mọi ứng dụng. Gợi ý code
không nhận chữ trong lúc soạn từ. Xem [cách chọn và kiểm tra](../../../docs/UBUNTU_COMMIT_ONLY.md).

Nhánh `fix/ubuntu-direct-focus` có module Fcitx5 thử nghiệm với hai input
method **OpenKey Telex** và **OpenKey VNI**, dùng engine C++ chung, cùng gói `.deb`
alpha. Chưa có UI cấu hình hoàn chỉnh hoặc macro trong addon. Session service tùy chọn có
tray riêng và [autostart opt-in](../../../docs/UBUNTU_SERVICE.md#tự-khởi-động-tray-sau-đăng-nhập--opt-in),
gói addon hiện tại alpha.27; alpha.11; build/install không tự bật autostart.

Đã có [UI preview Qt Quick/QML v0.4](../../../docs/UBUNTU_UI.md) với sidebar
theo Windows và theme sáng/tối. Build opt-in `OPENKEY_BUILD_UI=ON`; giao diện
đọc trạng thái lấy mẫu từ service và cấu hình người dùng đã lưu; có Apply
Preedit/Direct và DirectDiagnostics qua Fcitx5 và xác nhận runtime, chưa bảo đảm lưu bền;
trang Chính tả có CheckSpelling và UseModernOrthography khi addon hỗ trợ schema
(từ alpha.10), mặc định đều bật; addon cũ vẫn dùng được mode/diagnostics;
Gõ nhanh Telex dùng schema QuickTelex từ alpha.11, mặc định tắt, VNI không đổi;
trang Phím tắt đọc runtime toàn cục Fcitx5, không sửa hay đăng ký hotkey;
trang Tương thích hiển thị môi trường riêng UI, chia sẻ điều khiển mode với Tổng
quan và hướng dẫn giới hạn Direct/VS Code, chưa có chính sách theo ứng dụng;
trang Chuyển mã có chuẩn hóa Unicode/hoa-thường/bỏ dấu thủ công, không tự đọc
clipboard hoặc sửa tài liệu, chưa hỗ trợ chuyển bảng mã legacy;
chuyển đổi chạy bằng worker Qt Concurrent, nguồn tối đa 64 Ki đơn vị UTF-16,
có Hủy và không nhận kết quả cũ sau khi sửa nguồn/tùy chọn;
hai nút clipboard Dán/Sao chép chỉ chạy khi người dùng bấm, không theo dõi nền;
trang Giới thiệu có metadata riêng UI/Qt và giấy phép offline, không kiểm tra
cập nhật hoặc suy ra phiên bản addon đang nạp;
Nâng cao có JSON sao lưu theme/sidebar, xem trước rồi xác nhận khôi phục,
không sao lưu cấu hình Fcitx5, macro hoặc văn bản và không tự ghi file sao lưu;
Tổng quan phân biệt lỗi service/API runtime/file đã lưu, có Đọc lại chỉ đọc,
không coi dữ liệu đã lấy mẫu là kiểm tra sức khỏe engine;
mở từ menu tray sau khi cài component UI hoặc gói riêng `openkey-settings`
preview.1 (không kèm addon/tray). UI normal dùng
một cửa sổ/session bus; có `--offline` để xem UI không đọc dữ liệu.
Điều hướng trong cửa sổ dùng Ctrl+Tab/Ctrl+Shift+Tab và F1, không đăng ký
hotkey hệ thống; xem [phạm vi và giới hạn](../../../docs/UBUNTU_UI.md#điều-hướng-bàn-phím-trong-ui).

Workflow Linux có job UI headless riêng trên Ubuntu 24.04 (Qt từ APT), tắt
addon/service, chạy CTest và kiểm tra staged install; không phát hành UI trong
gói addon; có bước tạo/kiểm tra gói UI độc lập. [Phạm vi CI và giới hạn](../../../docs/UBUNTU_UI.md#ci-giao-diện-độc-lập).
Chưa nghiệm thu job này trên remote; kết quả local không thay kiểm thử runner.

Alpha.3 thêm lựa chọn **Preedit / Direct** trong cấu hình Fcitx5. Direct commit
từng ký tự, không gửi preedit khi client hỗ trợ surrounding-text; Preedit vẫn là
mặc định. Xem [cách bật và giới hạn](../../../docs/UBUNTU_INSTALL.md#chọn-cókhông-gạch-chân).

Alpha.4 sửa khởi tạo Direct khi ô nhập có selection sẵn và đổi context lúc idle,
không cần toggle EN–VI để reset từ cũ. Đây là kết quả test headless theo phản hồi
desktop; chưa khẳng định VS Code đã hoạt động. Có diagnostics tùy chọn không ghi
nội dung để phân biệt thiếu capability, context chưa hợp lệ và timeout.

## Gói cài Ubuntu

Chạy `bash scripts/build-linux-deb.sh` từ root repository để tạo `.deb` và checksum
trong `dist/linux/`. Script build Release, chạy test và kiểm tra addon từ gói đã
giải nén, không cài vào hệ thống. Xem [hướng dẫn cài/gỡ](../../../docs/UBUNTU_INSTALL.md).
Bản build trên Ubuntu 26.04 yêu cầu runtime của máy build; không mặc nhiên hỗ trợ
Ubuntu cũ hơn. CI có job build riêng trên Ubuntu 24.04, chưa chạy trên remote.

## Build và test

Session service v0.3 (single-instance, monitor và tray trạng thái tùy chọn;
có menu chuyển Telex/VNI/tiếng Anh (US), mở cấu hình Fcitx5, mở UI OpenKey nếu đã
cài component UI và thoát riêng tray):
[hướng dẫn service](../../../docs/UBUNTU_SERVICE.md). Build tùy chọn, tách khỏi addon;
không cần cài lại alpha.9 để dùng bộ gõ đang hoạt động.
Hotkey mở cấu hình X11 là prototype opt-in `OPENKEY_BUILD_X11_HOTKEY=ON` và
`--run-tray --x11-settings-hotkey`; mặc định không bắt phím, không hỗ trợ Wayland.
Xem [giới hạn và kiểm thử Xvfb](../../../docs/UBUNTU_SERVICE.md#hotkey-mở-cấu-hình-trên-x11--thử-nghiệm-opt-in).

Công cụ: compiler C++20 cho addon, CMake >= 3.16, Ninja và SDK Fcitx5 >= 5.0.14.
CTest Linux có thêm kiểm thử trình chạy profile VS Code bằng Bash/coreutils/grep,
dùng stub nên không cần cài hoặc mở VS Code. Xem [hồi quy launcher](../../../docs/UBUNTU_VSCODE_INPUT_INVESTIGATION.md#hồi-quy-trình-chạy--cập-nhật-2026-11-04).
Engine vẫn dùng C++17. Trên Ubuntu, tên gói SDK core là `libfcitx5core-dev`:

```bash
sudo apt update
sudo apt install build-essential cmake ninja-build libfcitx5core-dev
cmake -S . -B build/ubuntu-v0.2 -G Ninja \
  -DOPENKEY_BUILD_FCITX5=ON -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build/ubuntu-v0.2 --parallel 2
ctest --test-dir build/ubuntu-v0.2 --output-on-failure
```

Chạy từ root repository. Mặc định addon tắt để engine có thể build độc lập.
Target `openkey_fcitx5` tạo `openkey.so`; không khởi động hoặc thay cấu hình
Fcitx5 của người dùng khi build/test.

## Kiểm tra gói trước khi cài

```bash
DESTDIR="$PWD/build/ubuntu-v0.2/stage" cmake --install build/ubuntu-v0.2
```

Trong staging có module dưới `usr/lib/.../fcitx5/`, addon descriptor dưới
`usr/share/fcitx5/addon/` và hai input method dưới
`usr/share/fcitx5/inputmethod/`. Thư mục lib cụ thể phụ thuộc cấu hình CMake;
đường dẫn đầy đủ được ghi trong `build/ubuntu-v0.2/install_manifest.txt`.

Nếu muốn cài thử vào hệ thống, sau khi kiểm tra staging:

```bash
sudo cmake --install build/ubuntu-v0.2
```

Không cần chạy lệnh trên để chạy các test tự động. Nó chỉ cài các file OpenKey,
không đổi input framework, không restart daemon và không thêm OpenKey vào profile.
Khi đang dùng Fcitx5 trong desktop session, khởi động lại Fcitx5 theo hướng dẫn
desktop của bạn, mở công cụ cấu hình Fcitx5, bỏ lọc ngôn ngữ nếu cần và thêm
**OpenKey Telex (Experimental)** hoặc **OpenKey VNI (Experimental)**.
Không dùng `fcitx5 -r` một cách mặc định trên KDE Wayland: Fcitx5 có thể được KWin
khởi chạy bằng socket riêng. Xem [hướng dẫn Wayland chính thức](https://fcitx-im.org/wiki/Using_Fcitx_5_on_Wayland/en).

Để gỡ bản cài thử, chuyển sang input method khác, xem danh sách trong
`install_manifest.txt` rồi chỉ xóa các file OpenKey được liệt kê ở đó. Không xóa
cả thư mục Fcitx5 hoặc profile người dùng.

## Hành vi và giới hạn

- Chỉ xuất Unicode dựng sẵn. Dùng keysym để ánh xạ chữ/số; không coi keycode
  Wayland/evdev là keycode X11 trong engine.
- Ở chế độ Preedit, từ đang gõ nằm trong preedit; Space, Enter, dấu câu hoặc điều hướng commit từ
  rồi chuyển phím gốc cho ứng dụng. Không dùng clipboard, giả lập phím hoặc xóa
  văn bản đã commit. Chưa sửa dấu ở từ cũ ngoài preedit.
- Backspace ở Preedit xóa ký tự hiển thị, không chỉ xóa phím Telex/VNI cuối.
  Escape hủy preedit; reset từ client hủy preedit. Khi focus-out, Fcitx5 hoặc
  client đã phụ trách commit client preedit thì addon chỉ xóa trạng thái để
  tránh lặp từ; với server-side preedit, addon tự commit. Khi đổi input method,
  addon commit phần đang gõ. Hành vi trên ứng dụng thật vẫn cần kiểm thử desktop.
- Shift/Caps Lock giữ chữ hoa. Ctrl/Alt/Super shortcut commit từ rồi chuyển
  shortcut cho ứng dụng. Ô Password/Sensitive bỏ qua engine.
- Mỗi input context có composition riêng. Vì engine legacy dùng trạng thái
  toàn cục, prototype replay tối đa 256 sự kiện của từ trên event thread Fcitx5;
  đến giới hạn thì commit phần cũ trước phím tiếp theo. Đây không phải giải pháp
  đa luồng hoặc engine nhiều instance; cần đo độ trễ trước beta.
- Direct chỉ thay suffix thuộc từ engine đang quản lý, sau khi surrounding-text
  xác nhận edit trước. Các sự kiện đến sớm được xếp hàng; gặp snapshot thay đổi,
  selection, queue overflow hoặc timeout thì ngừng sửa. Chỉ chuyển tiếp phím gốc
  khi vị trí vẫn khớp snapshot đã biết; nếu context đã thay đổi thì giữ chữ chờ
  trong bảng phụ, cần Enter xác nhận chèn hoặc Escape hủy.
  Từ alpha.8, edit quay lại snapshot cũ phải có notification sau edit, không chỉ
  cache khớp. Alpha.9 giữ một từ và tối đa 32 Space để xóa Space rồi sửa tiếp từ;
  đổi context/focus hoặc gõ từ mới sẽ bỏ lịch sử này.
  Đây không phải cam kết hỗ trợ mọi Electron/Wayland frontend hoặc undo grouping.
- Chưa bật macro, cấu hình engine lưu bền, bảng mã legacy, smart-switch theo ứng dụng,
  global hotkey hay UI riêng. Fcitx5 quản lý chuyển input method ở giai đoạn này.

## Kiểm chứng

Đã build với GCC 15 và SDK Fcitx5 5.1.19. Có bảy mục CTest:

1. Engine smoke: chuyển mã Unicode/VNI.
2. Engine regression: Telex, Backspace và macro ở lớp engine.
3. Composition: Telex/VNI, chữ hoa, Backspace chuyển vị trí dấu, xen kẽ context
   và giới hạn sự kiện.
4. Addon: nạp module bằng `dlopen`, tạo addon qua factory thật, dùng frontend
   giả để kiểm tra preedit, commit, Escape, reset, deactivate, shortcut và ô nhạy cảm.
5. Install fixture: cài vào prefix riêng bên trong build, không ghi hệ thống.
6. Integration: Fcitx tự đọc descriptor và nạp module từ install fixture, chuyển
   key event qua pipeline thật, kiểm tra focus-out không lặp từ (cả client và
   server preedit), đổi Telex/VNI và quay lại ô nhập cũ. Không nạp frontend desktop.
7. Direct: commit tức thì/no preedit, Unicode code-point offsets, Telex/VNI,
   delayed/duplicate/out-of-order ACK, timeout/queue overflow, selection/cursor,
   đổi cấu hình và fallback. Integration cũng chạy Direct qua Fcitx pipeline thật.

Test headless không chứng minh tương thích Firefox/Chrome, LibreOffice, VS Code,
GTK/Qt hoặc GNOME/KDE Wayland/X11. Các mục này vẫn chưa nghiệm thu.
Xem [checklist nghiệm thu desktop](../../../docs/UBUNTU_INPUT_QA.md).

Tham khảo [API phát triển Fcitx5](https://fcitx-im.org/wiki/Develop_an_simple_input_method),
[kế hoạch Ubuntu](../../../docs/UBUNTU_DEVELOPMENT_PLAN.md) và
[task Ubuntu](../../../docs/UBUNTU_TASKS.md).

### Alpha.49 / UI preview.9

Simple Telex 1/2, macro CRUD/JSON/file, sửa từng hotkey Fcitx5 và quy tắc
InputStyle theo program ID: [hướng dẫn và giới hạn](../../../docs/UBUNTU_FEATURES_49.md).
Các chức năng mới cần addon/UI tương ứng; cài gói không tự đổi IM hoặc restart.

## Alpha.50 / UI preview.11

Context riêng, năm tùy chọn nâng cao, chuyển file lớn có Hủy/timeout và
sao lưu IM/phím tắt bằng file: [hướng dẫn và giới hạn](../../../docs/UBUNTU_FEATURES_50.md).

UI preview.12 và service mới: [menu mở Gõ tắt/Chuyển mã/Giới thiệu](../../../docs/UBUNTU_TRAY_PAGES.md).

Alpha.51 / UI preview.13: [ghi nhớ bộ gõ theo ứng dụng](../../../docs/UBUNTU_APP_MEMORY.md).

Alpha.52 / UI preview.14: [extension nhận diện ứng dụng GNOME](../../../docs/UBUNTU_GNOME_IDENTITY.md).

Alpha.53 / UI preview.15: [xem, sửa, xóa bộ gõ đã nhớ và xem trạng thái nhận diện](../../../docs/UBUNTU_APP_MEMORY.md).

UI preview.16: [sao lưu/khôi phục bảng nhớ ứng dụng bằng JSON/file, xem trước gộp/thay thế](../../../docs/UBUNTU_APP_MEMORY.md). Dùng addon alpha.53.

## Beta.2~alpha.8 — một bộ gõ "OpenKey"

Addon 0.2.52 gộp Telex/VNI/Simple Telex 1/2 thành **một** input method Fcitx5
`openkey`; kiểu gõ là cài đặt `InputType`, đổi trong menu biểu tượng Fcitx5,
tray OpenKey, OpenKey Settings hoặc `fcitx5-configtool`. Sau khi nâng cấp, xóa
các mục OpenKey cũ trong nhóm Fcitx5 và Add → OpenKey:
[hướng dẫn và giới hạn](../../../docs/UBUNTU_SINGLE_IM.md).

## Beta.2~alpha.7 — DEL trong terminal (thử nghiệm, mặc định tắt)

Addon 0.2.51 thêm `TerminalDeleteFix=False`. Bật bằng `fcitx5-configtool` →
Add-ons → OpenKey → **Sửa dấu trong terminal VS Code/Cursor bằng DEL (thử nghiệm)**,
hoặc đặt các dòng sau trong `~/.config/fcitx5/conf/openkey.conf` rồi reload cấu hình:

```ini
InputStyle=NativeDirect
TerminalDeleteFix=True
```

Chỉ bật khi thực sự cần và tắt lại (`False`) trước khi dùng vim/raw apps, SSH
hay terminal không rõ cấu hình. Không dùng CommitOnly và không có preedit gạch chân.
Tùy chọn chỉ nhận program `code`, `code-insiders`, `cursor` (không phân biệt hoa
thường; chấp nhận đường dẫn và hậu tố `.desktop`), cùng surrounding text hợp lệ,
không có selection, chỉ chứa khoảng trắng hoặc rỗng. URL/email và ứng dụng khác
không dùng DEL. Khi editor báo chữ thật, addon quay lại NativeDirect bình thường;
editor rỗng cũng có thể khớp chữ ký nên chữ ký này không chứng minh terminal focus.

Mỗi lần sửa, addon giữ tiền tố chung, commit N ký tự U+007F (DEL) rồi đuôi mới.
N không vượt số codepoint addon đã tự commit trong từ hiện tại; không xóa tiền tố
native, không mở lại từ trước dấu cách. Focus/reset, Enter/Tab, điều hướng,
Ctrl/Alt và Backspace vượt vùng đã ghi đều bỏ quyền sửa. Không log nội dung gõ.

**Giới hạn quan trọng:** trên GNOME Wayland, ibus thường chỉ báo program
`gnome-shell`, không phải Code/Cursor. Khi đó tùy chọn cố ý **không hoạt động**,
kể cả khi surrounding toàn dấu cách; không dùng tên app đoán hoặc cache GNOME
cũ để gửi DEL. Alpha.7 chưa giải quyết nhận diện app cho trường hợp này.
Cần frontend báo đúng program; không tự thay thiết lập ứng dụng/GNOME hay config
người dùng để ép nhận diện.

DEL chỉ xóa một codepoint khi line discipline đang canonical, UTF-8 (`IUTF8`)
và `VERASE=^?`. `IUTF8` tắt, mã hóa khác UTF-8, SSH tới host cấu hình lạ, vim/raw
apps, bracketed-paste hoặc app xử lý control char riêng có thể để lộ DEL, xóa sai
byte hoặc làm hỏng chữ. Addon không thể xác minh tty/host ở xa và cũng không thể
biết một commit đã thật sự đến PTY. Đây là tùy chọn thử nghiệm, không bảo đảm an
toàn cho mọi terminal; không bật khi gõ lệnh quan trọng.

Test giả lập canonical UTF-8 kiểm tra `ddaay laf tieengs vieetj` → `đây là tiếng việt`,
`goo` → `gô`, `gooo` → `goo`, giới hạn DEL, reset/focus/điều hướng và editor `mer` → `mẻ`.
Không đồng nghĩa đã xác minh VS Code/Cursor thật. Script thủ công chuẩn bị tại
`/tmp/openkey-e2e/term-alpha7.sh`; chỉ dùng profile tạm, accessibilitySupport=off,
terminal `cat`, không đổi config thật và không tự bật tùy chọn.

## Beta.2~alpha.9 — terminal VS Code/Cursor nhận diện qua GNOME (thử nghiệm)

Addon 0.2.53. `TerminalDeleteFix` vẫn **mặc định tắt**; nhãn mới: **Gõ dấu trong
terminal VS Code/Cursor bằng DEL (thử nghiệm)**. Cần `InputStyle=NativeDirect`
và `UseGnomeApplicationIdentity=True` (GNOME Wayland).

Nguyên nhân alpha.7 không chạy: GNOME ibus báo program `gnome-shell`, và giả định
"textarea chỉ có khoảng trắng" sai khi commit của addon nằm lại trong textarea.
Đo trên VS Code 1.148 (xterm.js 6.1, profile tạm, `cat`):

- Accessibility bật (screen reader mode): xterm bỏ qua `insertText` → PTY nhận
  `tieng ` dù textarea hiện `tiếng`. Chế độ này **không sửa được** trong addon.
- Accessibility tắt: chữ a-z/0-9 đi thẳng xuống PTY, không vào textarea; chỉ
  Space và chữ hoa vào textarea. Một commit `\x7f` + `ê` sau `tie` cho `tiê`.
- Hai commit trong cùng một phím chỉ giữ commit cuối (mutter text-input-v3), và
  commit nhiều ký tự bị bỏ khi phím trước còn đang giữ (rollover).

Alpha.9:

- Ứng dụng: program `code`/`cursor`… hoặc định danh GNOME bridge
  (`com.microsoft.VSCode.desktop`, `cursor.desktop`, `code.desktop`, codium…).
- `TerminalProbe`: chỉ coi là terminal khi một báo cáo surrounding bằng báo cáo
  trước cộng **đúng** các Space/chữ hoa đã gõ, có chữ thường bị nuốt trước đó
  (vd. `ls `). Editor echo mọi phím nên không khớp. Kết luận giữ đến khi đổi focus.
  Từ đầu tiên sau khi focus vào terminal giữ nguyên (gõ thô).
- Trước khi có bằng chứng editor (một phím chữ thường được echo), NativeDirect
  trong VS Code/Cursor không dự đoán sửa khi chưa có ACK (tránh `tieêngếng`).
- Mỗi phím chỉ một commit: N×DEL + đuôi mới. Nếu cần nhiều ký tự mà phím khác
  đang giữ hoặc auto-repeat, phím đó đi thô và từ dừng sửa (không mất chữ).
- Terminal đã nhận diện nhưng tùy chọn tắt: phím đi thô, không sửa surrounding.
- Screen reader mode echo chữ nên không bao giờ được coi là terminal (không DEL).

Yêu cầu phía VS Code/Cursor (người dùng tự đổi): `editor.accessibilitySupport`
`auto`/`off` và `editor.editContext` mặc định (true). Với
`accessibilitySupport=on` terminal mất dấu dù có/không có alpha.9.
Riêng Cursor không đọc `editor.editContext`; xem mục "Cursor — bật EditContext cho editor" bên dưới.
Giới hạn tty (canonical, `IUTF8`, `VERASE=^?`) như alpha.7 vẫn áp dụng.

## Kitty keyboard protocol — Claude Code trong terminal VS Code

VS Code 1.150 bật sẵn `terminal.integrated.enableKittyKeyboardProtocol`, và TUI
như Claude Code yêu cầu chế độ này (`CSI > 1 u`). Khi đó xterm.js 6.1 xử lý
**mọi** phím ở keydown (cả Space, chữ hoa) rồi hủy sự kiện: textarea không bao
giờ đổi, không có báo cáo surrounding nào sau phím native, nên bằng chứng echo
của `TerminalProbe` không bao giờ có. Trước bản sửa, mọi từ đi thô
(`ddang gox tieengs vieejt`, đo bằng ydotool 2026-12-10).

- Bằng chứng im lặng (`TerminalProbe::silent`): kể từ báo cáo hoặc lần void gần
  nhất, các phím plain đi native có ít nhất một Space, và sau Space đó
  `kSilentUs` (150 ms) vẫn không có báo cáo. Editor báo cáo Space trong vài ms.
  Chỉ áp dụng cho ngữ cảnh VS Code/Cursor có `SurroundingText` và đã từng báo cáo.
- Kiểm tra ở mỗi phím và bằng timer đúng hạn, nên gõ nhanh không cần dừng tay.
  Các từ đã đi thô trong cửa sổ im lặng được sửa như kết luận echo
  (`seedTerminalRepair`). Enter mở lại cửa sổ (ở đầu từ).
- Commit một ký tự của drainer không gắn với phím nào: Chromium tổng hợp keydown
  mà không có keyup, nên `_keyDownSeen` của xterm giữ đến lần nhả phím thật kế
  tiếp và commit nhiều ký tự trước đó bị bỏ (`gox` mất `DEL+õ` 3 ms sau khi sửa
  từ đầu). Sau commit drainer, phím tiếp theo coi như còn phím giữ
  (`terminalStepUnreleased`) đến khi có phím được nhả.
- Drainer đi theo báo cáo: mỗi commit một ký tự nằm lại trong textarea và được
  báo cáo; ký tự sau chờ báo cáo đó (`terminalAwaitReport`, dự phòng
  `kTerminalReportWaitUs` = 25 ms). Commit cách nhau 1 ms bị Mutter gộp trong một
  dispatch (chỉ giữ cái cuối) khi máy bận.
- `TerminalDeleteFix` mặc định bật từ alpha.17.

## Beta.2~alpha.10 — gõ nhanh (rollover) trong terminal VS Code/Cursor

Addon 0.2.54. Alpha.9 bỏ cả từ (gõ thô) khi phím mới được nhấn trong lúc phím
trước chưa nhả, vì xterm.js bỏ một commit nhiều ký tự khi còn phím đang giữ
(`_keyDownSeen` chỉ xóa ở keyup); commit một ký tự đi qua keypress nên vẫn nhận.

Alpha.10 không hoãn commit theo thời gian và không commit lúc nhả phím:

- Phím cần commit nhiều ký tự mà phím khác đang giữ → phím đi **thô** (xterm ghi
  như phím thường); addon ghi lại shell đang có gì (`terminalWord`).
- Phím kế tiếp khi không còn phím nào giữ gửi **một** commit như bình thường:
  N×DEL (shell − tiền tố chung) + phần đuôi đúng; DEL xóa luôn các phím thô.
- Space khi không giữ phím: sửa từ trong cùng commit với dấu cách. Space khi còn
  giữ phím: dấu cách đi thô, từ đã xong được sửa ở phím rảnh kế tiếp
  (`terminalCarry`, tối đa 64 codepoint).
- Enter khi không giữ phím: commit sửa trước rồi để Enter đi native. fcitx phát
  commit trước reply "not handled" và GNOME áp commit trước khi chuyển phím;
  đo 13/13 + 20 câu rollover ngẫu nhiên, đúng byte.
- Vẫn gõ thô như alpha.9: auto-repeat, Enter/Space khi còn phím giữ ở cuối dòng,
  Tab/mũi tên/phím tắt/Escape, đổi focus/reset, Backspace khi không còn chữ.

Kiểm thử sống (VS Code 1.148, profile tạm, `cat`, Simple Telex 1): rollover toàn
bộ câu `ddaay laf tieengs vieetj` (12 ms) → `ls đây là tiếng việt` 3/3; 20 câu
rollover ngẫu nhiên (xác suất 0.3–0.9, 8–12 ms) → đúng byte 20/20.

## Cursor — bật EditContext cho editor (2026-11-27)

Triệu chứng: trong Cursor 3.32 (nền VS Code 1.147), **editor** gõ ra chữ không dấu
(`tieengs vieetj`), còn **terminal** gõ đúng. Không cần bản OpenKey mới.

Nguyên nhân: Cursor không đọc `editor.editContext`; setting tương ứng là
`editor.experimentalEditContextEnabled`, bản stable mặc định `false`. Khi tắt,
editor dùng ô nhập kiểu cũ chỉ giữ ký tự vừa gõ, nên fcitx5 không nhận được
surrounding text (log: `capabilities=18 … cause=awaiting-surrounding-capability`)
và OpenKey phải để phím đi thô. VS Code 1.148 bật EditContext sẵn nên không bị.
Không sửa được trong OpenKey mà không dùng preedit gạch chân.

Cách sửa (trong `settings.json` của Cursor):

```json
"editor.experimentalEditContextEnabled": true,
"editor.accessibilitySupport": "off"
```

Xóa `"editor.editContext": false` nếu có (Cursor bỏ qua dòng này), rồi chạy
**Developer: Reload Window**.

Kiểm chứng (Cursor profile tạm, Simple Telex 1, alpha.10): editor
`đang gõ tiếng việt nhanh quá`; terminal (`cat`) `đây là tiếng việt`. Từ đầu tiên
ngay sau khi chuyển focus vào terminal vẫn giữ thô, như thiết kế alpha.9.

## Beta.2~alpha.15 — terminal mặc định của Ubuntu (Ptyxis/VTE)

Addon 0.2.59. Triệu chứng (alpha.14): trong terminal mặc định của Ubuntu
(Ptyxis 50.1, VTE 0.84 GTK4) không gõ được tiếng Việt: `ddoocj lapwja` ra nguyên
`ddoocj lapwja`. Bộ nhớ theo ứng dụng không phải nguyên nhân
(`org.gnome.Ptyxis.desktop` vẫn là Simple Telex).

Nguyên nhân: VTE không cài surrounding text. Log:
`capabilities=18 … cause=awaiting-surrounding-capability`, nên NativeDirect để
mọi phím đi thô. `TerminalDeleteFix` trước đây chỉ áp dụng cho VS Code/Cursor.

Alpha.15 (cần `TerminalDeleteFix=True`, như terminal VS Code/Cursor):

- Terminal VTE được nhận diện khi **cả hai** điều kiện đúng:
  - Định danh là terminal VTE: program, hoặc định danh GNOME bridge
    `org.gnome.Ptyxis.desktop`. Danh sách còn có GNOME Terminal, Console (kgx),
    Tilix, xfce4-terminal, mate-terminal, Terminator, Guake và LXTerminal.
  - Ô đang focus không có capability SurroundingText.

  Ô tìm kiếm và ô cài đặt của Ptyxis có surrounding text nên vẫn dùng NativeDirect.
- Không cần TerminalProbe, vì VTE không có textarea phản chiếu. Từ đầu tiên của
  dòng đầu tiên cũng có dấu.
- Mỗi phím chữ chỉ một commit (N×DEL + đuôi mới). Không dùng preedit,
  deleteSurroundingText hay phím giả. VTE ghi mọi commit xuống PTY và không bỏ
  commit khi phím khác đang giữ, nên không cần xử lý rollover như xterm.js.
- Thứ tự phím: GNOME chuyển phím mà IM không nhận qua hàng đợi sự kiện của
  Clutter (frame sau), còn commit đi ngay. Vì vậy commit của phím sau có thể tới
  trước phím đó. Đo được một lần: Space thô rồi commit `v` thành `tiếngv iệt`.
  - Các phím mà VTE vẫn đổi ra đúng byte đó đều được commit:
    - ASCII in được (Space, dấu câu).
    - Enter (`\r`) và Tab (`\t`).
    - Backspace trong từ của OpenKey (`\x7f`).
  - Phím điều hướng, keypad, F-key, phím tắt và Backspace ngoài từ đi native.
- Các trường hợp vẫn gõ thô:
  - Từ đã bắt đầu trước khi định danh tới.
  - Terminal VS Code: từ bị bỏ sửa vì auto-repeat. Phần còn lại của từ giữ thô
    cho tới ranh giới, không mở composition mới giữa từ.
- Tùy chọn tắt: phím đi thô như trước.

Giới hạn tty như alpha.7: canonical, `IUTF8`, `VERASE=^?`. Readline của bash
xóa một ký tự cho mỗi DEL. Ô mật khẩu trong terminal (sudo) không có cờ password,
nên hãy chuyển sang tiếng Anh trước khi gõ mật khẩu.
