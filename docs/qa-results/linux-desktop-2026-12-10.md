# Nghiệm thu gõ trên desktop Ubuntu — 2026-12-10

Máy: Ubuntu, GNOME Shell 50 Wayland, Fcitx5 qua frontend IBus của GNOME.
OpenKey NativeDirect, Simple Telex 1 (GNOME Text Editor nhớ Telex), cấu hình
`TerminalDeleteFix=True`. Addon: bản build alpha.17 (0.2.61) trước khi đóng gói,
nạp bằng `FCITX_ADDON_DIRS`. Công cụ: [scripts/linux-desktop-qa/qa.py](../../scripts/linux-desktop-qa/qa.py).

Mỗi ứng dụng chạy trong cửa sổ mới với profile tạm. ydotool chỉ gõ khi
extension GNOME báo đúng ứng dụng đang focus. Ô văn bản được đọc lại qua
clipboard (Ctrl+A, Ctrl+C); terminal được đọc lại bằng chương trình raw-mode ghi
từng dòng nhận từ PTY (`rec.py`, chế độ thường và kitty `CSI > 1 u` như Claude Code).

## Ca kiểm thử

| Ca | Phím | Mong đợi | Cách gõ |
| --- | --- | --- | --- |
| telex-40ms | `ddang gox tieengs vieejt` | `đang gõ tiếng việt` | 40 ms/phím |
| telex-40ms-2 | `nguwowif ddangw hocj khoong theer gox dduwowcj` | `người đăng học không thể gõ được` | 40 ms/phím |
| fast-12ms | `hoom nay tooi ddi hocj vowis cacs banj` | `hôm nay tôi đi học với các bạn` | 12 ms/phím |
| rollover-30ms | `chungs tooi ddang kieerm thuwr gox tieengs vieejt` | `chúng tôi đang kiểm thử gõ tiếng việt` | đè phím, 30 ms/sự kiện |

## Kết quả (bản build cuối)

| Ứng dụng | Kết quả | Ghi chú |
| --- | --- | --- |
| GNOME Text Editor | 4/4 | |
| LibreOffice Writer | 4/4 | AutoCorrect viết hoa chữ đầu câu; phần tiếng Việt đúng |
| Chrome 159 (textarea) | 4/4 | |
| Firefox 161 snap (textarea) | 4/4 | |
| VS Code 1.150 editor | 4/4 | |
| VS Code terminal, chế độ thường | 4/4 | 2 lần chạy liên tiếp |
| VS Code terminal, kitty (như Claude Code) | 4/4 | 2 lần chạy liên tiếp |
| Ptyxis | 4/4 | |

Tổng: 32/32 (VS Code terminal thêm một lần chạy riêng: 16/16).

## Lỗi tìm thấy và đã sửa trong đợt này

| Hiện tượng | Nguyên nhân | Sửa |
| --- | --- | --- |
| Claude Code trong terminal VS Code ra nguyên `ddang gox tieengs vieejt` | Kitty keyboard protocol: textarea xterm không đổi, `TerminalProbe` không nhận ra terminal | Bằng chứng im lặng (`xterm-silent`) |
| Dòng đầu sau focus: `gox` ra `go` | Commit drainer không có keyup; xterm bỏ commit nhiều ký tự tiếp theo | `terminalStepUnreleased` |
| Kitty, dòng đầu: `đggõ`; thường, đè phím: `tiêếng` | Commit drainer cách 1 ms bị Mutter gộp | Drainer chờ báo cáo textarea |

Kết quả trước khi sửa lỗi cuối (bản alpha.16): VS Code terminal 10/12.

## Chưa bao phủ

- Thanh địa chỉ Chrome/Firefox, gợi ý/IntelliSense, selection, undo/redo, Backspace
  giữa từ, đổi focus giữa chừng.
- VNI, Telex đầy đủ ngoài GNOME Text Editor, macro, các bảng mã.
- KDE, X11/XWayland, Qt ngoài LibreOffice, GNOME Terminal (chỉ Ptyxis).
- Gõ bằng bàn phím thật; ydotool đi qua uinput như bàn phím thật nhưng nhịp đều.
- VS Code với `editor.accessibilitySupport` khác `off` khi máy có
  `force-renderer-accessibility`: terminal ra chữ không dấu (giới hạn đã biết của
  screen reader mode xterm); profile QA đặt `off` như profile người dùng.
- Cài đặt mới trên tài khoản chưa có cấu hình (mặc định `TerminalDeleteFix`
  chỉ kiểm bằng test tự động).

APT: nâng cấp thật `3.1.0~beta.2~alpha.15-1` → `alpha.16-1` lúc 09:08:48;
cấu hình OpenKey và bảng nhớ theo ứng dụng còn nguyên.
