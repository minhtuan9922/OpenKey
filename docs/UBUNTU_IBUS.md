# OpenKey cho IBus (alpha)

Bản OpenKey chạy trực tiếp trong IBus, không cần Fcitx5. Giao diện cài đặt, tray
và engine tiếng Việt dùng chung mã với bản Fcitx5. Có hai chế độ gõ: có gạch chân
(**Preedit**, mặc định) và không gạch chân (**Direct**, thử nghiệm từ alpha.4).

## Cài đặt

```bash
sudo apt install ./openkey-ibus_3.1.0~alpha.12-1_amd64.deb
```

Gói `openkey-ibus` thay thế gói `openkey` (bản Fcitx5), vì hai gói cài cùng
`openkey-settings` và tray. Cấu hình của hai bản nằm riêng nên quay lại bản kia
không mất gì.

Mỗi phiên chỉ có một bộ khung giữ vai trò IBus. Nếu đang dùng Fcitx5:

1. `im-config -n ibus`
2. Tắt tự khởi động Fcitx5: bỏ `~/.config/autostart/org.fcitx.Fcitx5.desktop` nếu có.
3. Đăng xuất rồi đăng nhập lại.
4. GNOME: **Cài đặt → Bàn phím → Nguồn nhập → Thêm → Tiếng Việt → OpenKey**.
   Desktop khác: `ibus-setup` → Input Method → Add.

Quay lại Fcitx5: cài lại gói `openkey`, chạy `im-config -n fcitx5`, bật lại tự
khởi động Fcitx5 rồi đăng nhập lại.

## Lệnh cài đặt trên GNOME

Xem nguồn nhập hiện tại trước khi đổi; lệnh `set sources` thay cả danh sách, nên
giữ lại các nguồn khác nếu bạn cần:

```bash
gsettings get org.gnome.desktop.input-sources sources
gsettings get org.gnome.desktop.input-sources per-window
```

Chỉ dùng OpenKey, đổi Việt/Anh bằng `Control+space` (nên dùng khi bật nhớ theo ứng dụng):

```bash
gsettings set org.gnome.desktop.input-sources sources "[('ibus', 'openkey')]"
```

Dùng cả English (US) và OpenKey, đổi nguồn bằng `Super+Space`:

```bash
gsettings set org.gnome.desktop.input-sources sources "[('xkb', 'us'), ('ibus', 'openkey')]"
```

Một nguồn nhập chung cho mọi cửa sổ, hoặc riêng cho từng cửa sổ:

```bash
gsettings set org.gnome.desktop.input-sources per-window false   # chung
gsettings set org.gnome.desktop.input-sources per-window true    # riêng
```

Kiểm tra bộ gõ đang chạy và biến môi trường:

```bash
ibus engine                              # openkey khi OpenKey là nguồn nhập
env | grep -E 'IM_MODULE|XMODIFIERS'     # không còn chữ fcitx
gnome-extensions info openkey-app-identity@openkey.local   # State: ACTIVE
```

## Khác bản Fcitx5

| | Fcitx5 | IBus |
| --- | --- | --- |
| Chế độ gõ | Preedit, Direct, CommitOnly, NativeDirect | Preedit, Direct |
| Tiếng Anh | Bộ gõ `keyboard-us` riêng | Trạng thái tắt gõ trong OpenKey |
| Phím tắt | Phím chung của Fcitx5 | Phím riêng của OpenKey, chỉ khi OpenKey là nguồn nhập |
| Chuyển nhóm | Có | Lưu nhưng không có tác dụng |
| Cấu hình | `~/.config/fcitx5/conf/openkey*.conf` | `~/.config/openkey/ibus*.conf` |

Phím Việt/Anh mặc định là `Control+space`. Quy tắc theo ứng dụng nhận Preedit và
Direct; NativeDirect được coi là Direct, CommitOnly là Preedit. Cấu hình không tự chuyển giữa hai bản; dùng
sao lưu/khôi phục JSON trong giao diện (bản sao có CommitOnly hoặc NativeDirect sẽ bị từ chối).

## Không gạch chân (Direct, thử nghiệm)

Bật tại **Cài đặt OpenKey → Chế độ gõ → Không gạch chân (Direct)**. Trên GNOME cần
extension OpenKey Application Identity (đi kèm gói); không cần bật nhớ theo ứng dụng.
Muốn một ứng dụng vẫn dùng gạch chân, thêm quy tắc Preedit cho nó.

Mọi chữ của từ đều gửi qua IBus, không trộn với phím gốc, nên thứ tự giữ nguyên khi
gõ nhanh. Ngoại lệ là chữ đầu tiên của từ trong Chrome và VS Code (xem bảng). Cách sửa chữ tùy ô nhập:

| Ô nhập | Cách sửa |
| --- | --- |
| Có surrounding text (GTK, Chrome, LibreOffice, editor VS Code) | Xóa rồi chèn. Lệnh xóa chờ ứng dụng báo lại lần sửa trước, tối đa 500 ms (1500 ms nếu ứng dụng đang treo, 100 ms nếu đã một lần im lặng), vì GNOME đổi số ký tự ra byte theo nội dung ứng dụng báo gần nhất |
| Chrome, Chromium, Edge, Brave, Vivaldi, Opera và ứng dụng web cài từ đó | Như trên, nhưng chữ đầu mỗi từ đi bằng phím gốc. Chrome biến chữ do bộ gõ gửi thành văn bản không có `keydown`, nên trước alpha.9 ô đang chọn của Google Sheets không nhận chữ nếu chưa nhấp đúp |
| Khai báo là terminal (Ptyxis, GNOME Terminal) | Một lần gửi gồm các ký tự DEL và phần chữ mới |
| Terminal VS Code, Cursor, VSCodium… | Như trên, sau khi phân biệt với editor: chữ đầu tiên đi bằng phím gốc, chỉ editor báo lại. Từ đầu tiên sau khi vào terminal hiện trễ 150 ms |
| Firefox và các bản dựng từ Firefox, Thunderbird | Dùng gạch chân. Firefox báo nội dung chậm một nhịp hoặc không báo, và GNOME không chuyển phím Backspace của bộ gõ, nên không có cách xóa chữ nào chắc chắn |
| Không hỗ trợ, hoặc GNOME chưa cho biết ứng dụng | Dùng gạch chân |

GNOME gom các lần gửi theo lượt và chỉ giữ chữ cuối cùng của mỗi lượt, nên hai lần
gửi luôn cách nhau: chờ ứng dụng báo lại, hoặc 20 ms. Terminal VS Code phải báo đã nhận lần trước. Lệnh xóa đôi
khi bị ứng dụng bỏ qua; báo cáo sau đó cho thấy chữ cũ còn nguyên, và engine sửa lại
tối đa ba lần.

Khi máy giật: ứng dụng còn chạy luôn báo vị trí con trỏ sau mỗi phím. Không có tín hiệu
đó nghĩa là nó đang treo, và engine chờ tới 1500 ms thay vì đoán. Nếu vẫn nhầm editor VS
Code là terminal, báo cáo đầu tiên có chữ gửi bằng phím gốc sẽ cho thấy điều đó (terminal
không bao giờ hiện chữ này), và engine thay các ký tự DEL đã gửi bằng chữ đúng.

Giới hạn:

- Ứng dụng treo lâu hơn 1500 ms, hoặc nhấn Enter, phím tắt khi nó đang treo, vẫn có thể
  làm sai một từ. Ứng dụng treo ngay khi vừa nhận focus có thể chưa kịp bật bộ gõ: các
  phím khi đó không qua OpenKey và hiện nguyên (`dd`).
- Terminal cần dòng lệnh hiểu DEL là xóa một ký tự (bash, zsh, Claude Code). Trong
  vim chế độ lệnh, SSH tới máy cấu hình lạ hoặc khi nhập mật khẩu (`sudo`), tắt tiếng Việt trước.
- Terminal chạy trong trang web (Chrome, Firefox) không phân biệt được với ô nhập
  thường, nên sẽ gõ sai dấu. Thêm quy tắc Preedit cho trình duyệt nếu cần.
- VS Code với `editor.accessibilitySupport` là `on` làm terminal bỏ các lần sửa.
- Sau khi chuyển cửa sổ sang VS Code, từ đầu tiên trong terminal hiện trễ tới 250 ms
  (chữ đầu hiện ngay): VS Code chỉ cho biết đó là editor hay terminal sau phím đầu.
  Trước alpha.8 từ này có gạch chân, và trong terminal có thể làm sai từ kế tiếp.
- Discord, Slack, Claude và ứng dụng Electron khác cũng chỉ báo nội dung sau phím đầu.
  Từ alpha.10 chữ đầu đi bằng phím gốc rồi chờ báo cáo (khoảng 10 ms, tối đa 250 ms), nên
  không còn gạch chân. Ứng dụng chưa có trong danh sách `wakesLate` được nhận ra sau lần
  gõ đầu, nên từ đầu tiên sau mỗi lần khởi động engine vẫn có thể có gạch chân.
- Gõ trong khoảng vài chục ms ngay sau khi chuyển cửa sổ, khi GNOME chưa cho biết tên
  ứng dụng, thì từ đầu tiên vẫn có thể có gạch chân.
- Chế độ có gạch chân (Preedit) trong terminal VS Code: sau khi chuyển cửa sổ, vài từ
  đầu có thể bị lặp hoặc mất chữ (`đangđang`). Chưa sửa; dùng Direct cho VS Code.

## Kiến trúc

- `ibus/PreeditSession.h`: luồng phím của một từ, giống style Preedit của addon.
- `ibus/DirectSession.h`: chế độ Direct. So chữ ứng dụng đang có với chữ cần có và
  gửi phần khác nhau; nhận báo cáo của ứng dụng để biết khi nào được xóa.
- `ibus/Application.*`: cài đặt, Việt/Anh, phím tắt, nhớ theo ứng dụng.
- `ibus/main.cpp`: engine IBus. Chữ gạch chân gửi với mode COMMIT, nên khi mất
  focus hoặc reset IBus tự giữ lại từ; engine không gửi lần nữa.
- `ibus/Controller.*`: `org.openkey.IBus` trên session bus, `/controller`. Cùng
  phương thức và định dạng cấu hình như Fcitx5.
- `linux/Backend.h`: nơi duy nhất chọn UI và tray nói chuyện với bên nào. Biến
  `OPENKEY_BACKEND=fcitx5|ibus` ghi đè lựa chọn lúc build.

## Build và kiểm thử

```bash
cmake -S . -B build/ibus -G Ninja -DOPENKEY_BUILD_IBUS=ON -DOPENKEY_BUILD_UI=ON -DOPENKEY_BUILD_SERVICE=ON
cmake --build build/ibus && ctest --test-dir build/ibus --output-on-failure
bash scripts/build-linux-ibus-deb.sh   # gói DEB
```

`Tests/RunIbusTests.sh` chạy `ibus-daemon` riêng với bus, cấu hình và địa chỉ
riêng; không đụng tới bộ gõ của phiên đang dùng.

`scripts/linux-ibus-lab/session.sh <engine> <ứng dụng>` gõ vào ứng dụng thật trong một
phiên GNOME ẩn, có HOME, D-Bus và IBus riêng, nên không đụng tới desktop đang dùng.
Ứng dụng: `gtk terminal chrome cell omnibox firefox code code-kitty writer overview arcmenu switch electron` và `lag-gtk lag-terminal
lag-chrome lag-electron lag-editor lag-code` (tạm dừng ứng dụng, GNOME Shell hoặc engine
100–800 ms khi đang gõ và sau khi chuyển cửa sổ, rồi ép tải CPU; `lag-code` là terminal VS Code)
(`electron` cần `LAB_ELECTRON=<thư mục ứng dụng Electron>`, ví dụ
`~/.config/discord/app-<phiên bản>`; nó chạy trang thử trên một bản sao;
`cell` mô phỏng ô đang chọn của bảng tính: chỉ nhận chữ sau `keydown`;
`arcmenu` cần `LAB_ARCMENU=<thư mục extension ArcMenu>`). Phiên này
dùng extension OpenKey Application Identity trong mã nguồn. `firefox`
cần `LAB_FIREFOX=<đường dẫn tới chương trình>`: bản snap dùng
`/snap/firefox/current/usr/lib/firefox/firefox` (không phải `/usr/bin/firefox`),
hoặc bản tải từ mozilla.org.

## Kiểm thử máy giật lag (alpha.11, 30/12/2026)

Phiên GNOME ẩn, số câu đúng; các ca này chưa chạy trên desktop thật.

| Ca | alpha.10 | alpha.11 |
| --- | --- | --- |
| `lag-gtk` | 22/24 | 24/24 |
| `lag-terminal` | 23/24 | 24/24 |
| `lag-chrome` | 28/34 | 34/34 |
| `lag-electron` | 24/34 | 34/34 |
| `lag-editor` | sai ít nhất 15 câu, hết giờ trước khi xong | 34/34 |
| `lag-code` | 33/34 (câu trượt do kịch bản thử) | 34/34 |

alpha.10 đo một lượt, bắt đầu treo sau 0,1 hoặc 0,3 giây; alpha.11 sau 0,2 hoặc 0,3 giây.
alpha.10 nhầm editor VS Code là terminal khi máy chậm và chèn ký tự DEL vào văn bản.

## Nghiệm thu desktop (alpha.11, 31/12/2026)

GNOME Wayland, chế độ Direct, ydotool, `scripts/linux-desktop-qa/ibus.py`:

| Phần | Lượt 1 | Lượt 2 |
| --- | --- | --- |
| `super` | 4/5 | 15/15 |
| `tray` | 10/10 | không chạy lại |
| `memory` | 7/7 | 7/7 |
| `overview` (ô tìm kiếm của GNOME) | 10/15 | 15/15 |

Năm câu `overview` trượt do kịch bản: `memory` chạy trước để Text Editor ở kiểu VNI. Đã
sửa kịch bản trước lượt 2. Câu `super` trượt là một lần đọc Text Editor về trống, như ở
alpha.2 và alpha.7; chưa rõ nguyên nhân, không lặp lại ở lượt 2 và 60 lần trong phiên ẩn.

Phiên GNOME ẩn, chạy ở cả Direct và Preedit: `firefox` 66/66 (bản snap 162), `writer` 9/9,
`overview` 38/38.

## Nghiệm thu desktop (alpha.10, 29/12/2026)

Người dùng xác nhận gõ được trên Discord thật sau khi cài. Phiên GNOME ẩn: `electron`
(engine Electron của Discord) 6/6 (engine alpha.9: 0/6), `switch` 20/20, `code` 76/76,
`chrome` 66/66, `cell` 26/26, `gtk` 42/42, `terminal` 12/12.

## Nghiệm thu desktop (alpha.9, 29/12/2026)

Người dùng xác nhận gõ được trên Google Sheets thật sau khi cài. Phiên GNOME ẩn: `cell`
26/26 (engine alpha.8: 0/26), `chrome` 66/66, `omnibox` 8/8, `code` 76/76, `gtk` 42/42.

## Nghiệm thu desktop (alpha.8, 29/12/2026)

GNOME Wayland, chế độ Direct, ydotool, kịch bản tạm: Alt+Tab từ Text Editor rồi gõ ngay
hoặc sau 0,3 và 1 giây. VS Code editor 4/4, terminal VS Code (kitty) 4/4, Chrome 3/3, không
lần nào hiện gạch chân. Engine mới được nạp bằng `ibus restart`, không cần đăng xuất vì
extension không đổi.

## Nghiệm thu desktop (alpha.7, 29/12/2026)

GNOME Wayland, chế độ Direct, `scripts/linux-desktop-qa/ibus.py overview`, ba lượt với
ô tìm kiếm của ArcMenu mở bằng phím Super: 14/15, 15/15, 15/15. Ca trượt là một lần đọc
Text Editor về trống, chưa rõ nguyên nhân, không lặp lại. Ô tìm kiếm của GNOME (thử
trên alpha.6): 15/15.

## Nghiệm thu desktop (alpha.5, 25/12/2026)

GNOME Wayland, chế độ Direct, gõ bằng ydotool (40 ms, 12 ms và phím gối nhau 30 ms):
Text Editor, LibreOffice Writer, Chrome, Ptyxis, VS Code (editor, terminal thường và
kitty) 28/28, không lần nào hiện gạch chân; Firefox 4/4 với gạch chân. Phím Super 5/5,
khay, phím chuyển và nhớ theo ứng dụng 17/17.

## Nghiệm thu desktop (alpha.1, 2026-12-24)

Ubuntu 26.04, GNOME 50 Wayland, `ydotool`, `scripts/linux-desktop-qa/qa.py`: GNOME
Text Editor, LibreOffice Writer, Chrome, Firefox, Ptyxis, VS Code (editor, terminal
thường và kitty) đều đúng 4/4 ca, gồm gõ nhanh 12 ms và gõ gối phím.

## Nghiệm thu desktop (alpha.2, 2026-12-24)

Cùng máy, `ydotool`, `scripts/linux-desktop-qa/ibus.py [super tray memory]` và các
kịch bản tạm trước nó (bộ ca alpha.1 ở trên chưa chạy lại đủ trên alpha.2):

| Thử | Kết quả |
| --- | --- |
| Bấm Super khi từ còn gạch chân (Text Editor) | Lượt đầu ô đọc về trống, chưa rõ nguyên nhân; 16 lượt sau giữ nguyên từ |
| Đổi 4 kiểu gõ và tiếng Anh từ menu tray, rồi gõ | 5/5 |
| `Control+space` tắt rồi bật tiếng Việt | 2/2 |
| Mở Cài đặt, Gõ tắt, Giới thiệu từ menu tray | 3/3 mở được |
| Nhớ theo ứng dụng: Text Editor và LibreOffice Writer, chuyển bằng Alt+Tab | 8/8 |

Chưa thử: ứng dụng X11 và Qt, đổi từng tùy chọn trong cửa sổ cài đặt, danh sách
đã nhớ sau khi khởi động lại máy.

## Nhớ theo ứng dụng

Mặc định tắt. Trên GNOME Wayland cần bật cả **Nhớ bộ gõ theo ứng dụng** và **Nhận
diện ứng dụng GNOME**, cùng extension `openkey-app-identity` đi kèm gói.

- Nhớ kiểu gõ và Việt/Anh của OpenKey theo ứng dụng, không theo cửa sổ. Không nhớ
  nguồn nhập đổi bằng `Super+Space` hoặc biểu tượng nguồn nhập của GNOME: cách đó
  tắt hẳn OpenKey, và khi `per-window` tắt thì đổi luôn ở mọi ứng dụng. Để mọi lần
  đổi Việt/Anh đều được nhớ, chỉ để OpenKey làm nguồn nhập (xem
  [Lệnh cài đặt trên GNOME](#lệnh-cài-đặt-trên-gnome)).
- Khi `per-window` bật, cửa sổ mới có thể mở bằng nguồn nhập khác; ghi nhớ chỉ có
  tác dụng sau khi chuyển sang OpenKey.
- Ô tìm kiếm mở bằng phím Super có chế độ riêng như một ứng dụng: ô của GNOME từ
  alpha.6, ô của ArcMenu từ alpha.7. Hai ô dùng chung một chế độ, tên
  trong danh sách là "Ô tìm kiếm GNOME (phím Super)". Lần đầu mở, ô này lấy chế độ
  đang dùng; đổi chế độ trước hoặc trong khi gõ chỉ đổi của ô tìm kiếm. Sau khi
  nâng cấp cần đăng xuất rồi đăng nhập lại để GNOME nạp extension mới.
- Từ alpha.12, phím chuyển Việt/Anh có tác dụng ngay khi ô tìm kiếm còn trống. Lúc đó
  GNOME chưa đưa phím nào tới bộ gõ, nên extension chuyển cho OpenKey phím bổ trợ, phím
  chức năng, phím cách và tổ hợp có Ctrl/Alt/Super; không chuyển chữ và số được gõ.

## Giới hạn đã biết

- Nhớ theo ứng dụng: sau khi chuyển cửa sổ, OpenKey cần khoảng 70 ms để nhận diện
  ứng dụng. Từ alpha.3, kiểu gõ đổi trong khoảng đó, hoặc từ menu tray khi không có
  ô nhập nào được focus, vẫn được nhớ. Nếu rời ứng dụng trước khi nhận diện xong thì
  lựa chọn bị bỏ, không gán nhầm sang ứng dụng khác.
- Nếu tiêu điểm bị lấy đi khi từ còn gạch chân (cửa sổ khác tự bật lên), ứng dụng
  GTK, Firefox và LibreOffice bỏ từ đó. Alt+Tab không bị. Từ alpha.2, bấm
  Ctrl/Alt/Super chốt từ trước nên mở Overview bằng Super không làm mất từ.
- Ô tìm kiếm GNOME: nếu đóng nó khi chữ còn được bôi chọn (`Ctrl+A`), lần tìm sau
  mất một chữ ở từ đầu. Đây là lỗi của GNOME Shell 50, gõ tiếng Anh cũng bị.
- GNOME giữ nguồn nhập, có thể riêng cho từng cửa sổ (`per-window`). Tray và giao
  diện đổi kiểu gõ và Việt/Anh của OpenKey, không đổi nguồn nhập của cửa sổ; dùng
  `Super+Space` cho việc đó.
- Biến `QT_IM_MODULE=fcitx`/`XMODIFIERS=@im=fcitx` còn sót trong `~/.bash_profile`
  có thể làm ứng dụng Qt/X11 không gõ được với IBus. Xóa các dòng đó rồi khởi động
  lại máy: nếu tài khoản bật linger (`loginctl show-user $USER -p Linger`), đăng
  xuất không xóa được giá trị cũ. Kiểm tra: `env | grep -E 'IM_MODULE|XMODIFIERS'`.
