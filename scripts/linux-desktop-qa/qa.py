#!/usr/bin/env python3
"""OpenKey Linux desktop QA with ydotool (GNOME Wayland, Shell 50).

Run inside the desktop session, hands off keyboard and mouse:
    python3 scripts/linux-desktop-qa/qa.py [text-editor libreoffice chrome firefox vscode ptyxis]
Needs ydotoold (socket $YDOTOOL_SOCKET or /run/user/$UID/.ydotool_socket), wl-clipboard,
OpenKey selected with NativeDirect, and the GNOME extension openkey-app-identity enabled
(GetFocus is the focus guard). Each app runs in a new window with a temporary profile; keys are
typed only while that app is focused (VS Code: a marker in the opened file proves the QA window).
Results: printed, and results.json in the temporary directory. The per-app input method memory
is restored afterwards.
"""
import json, os, shutil, subprocess, sys, tempfile, time

QA = os.path.dirname(os.path.abspath(__file__))
SOCK = os.environ.get("YDOTOOL_SOCKET", f"/run/user/{os.getuid()}/.ydotool_socket")
ENV = dict(os.environ, YDOTOOL_SOCKET=SOCK)
RESULTS = []
AUTOCAP = {"LibreOffice Writer": True}

CASES = [  # (label, keys, expected, mode, speed)
    ("telex-40ms", "ddang gox tieengs vieejt", "đang gõ tiếng việt", "type", 40),
    ("telex-40ms-2", "nguwowif ddangw hocj khoong theer gox dduwowcj", "người đăng học không thể gõ được", "type", 40),
    ("fast-12ms", "hoom nay tooi ddi hocj vowis cacs banj", "hôm nay tôi đi học với các bạn", "type", 12),
    ("rollover-30ms", "chungs tooi ddang kieerm thuwr gox tieengs vieejt", "chúng tôi đang kiểm thử gõ tiếng việt", "roll", 30),
]

CODES = dict(zip("1234567890", range(2, 12)))
for row, start in (("qwertyuiop", 16), ("asdfghjkl", 30), ("zxcvbnm", 44)):
    for i, c in enumerate(row): CODES[c] = start + i
CODES[" "] = 57; CODES["\n"] = 28; CODES["."] = 52; CODES["/"] = 53


class FocusLost(Exception):
    pass


def sh(*args, **kw):
    return subprocess.run(args, env=ENV, check=True, **kw)


def focus():
    owner = subprocess.run(["gdbus", "call", "--session", "--dest", "org.freedesktop.DBus", "--object-path",
                            "/org/freedesktop/DBus", "--method", "org.freedesktop.DBus.GetNameOwner", "org.gnome.Shell"],
                           capture_output=True, text=True).stdout.strip().strip("(',)")
    out = subprocess.run(["gdbus", "call", "--session", "--dest", owner, "--object-path", "/org/openkey/FocusedApplication",
                          "--method", "org.openkey.FocusedApplication1.GetFocus"], capture_output=True, text=True).stdout
    parts = out.strip("()\n").split(", ")
    return (parts[0].strip("'"), parts[1].strip("'")) if len(parts) >= 2 else ("", "")


def key(*combo):  # evdev codes, pressed in order, released in reverse
    sh("ydotool", "key", *[f"{c}:1" for c in combo], *[f"{c}:0" for c in reversed(combo)])


def guard(target):
    now = focus()
    if now != target:
        raise FocusLost(f"focus moved to {now}, expected {target}")


def type_keys(target, text, mode="type", speed=40):
    guard(target)
    if mode == "type":
        sh("ydotool", "type", "-d", str(speed), text)
    else:  # rolling overlap: next key down before previous key up
        ev, prev = [], None
        for ch in text:
            k = CODES[ch]
            if prev == k: ev.append(f"{prev}:0"); prev = None
            ev.append(f"{k}:1")
            if prev is not None: ev.append(f"{prev}:0")
            prev = k
        if prev is not None: ev.append(f"{prev}:0")
        sh("ydotool", "key", "-d", str(speed), *ev)
    guard(target)


def clipboard_text(target):
    guard(target)
    subprocess.run(["wl-copy", "--clear"], env=ENV)
    key(29, 30); time.sleep(0.2); key(29, 46); time.sleep(0.5)  # Ctrl+A, Ctrl+C
    out = subprocess.run(["wl-paste", "--no-newline"], capture_output=True, text=True, env=ENV, timeout=5).stdout
    if not out:  # first copy after launch can race the clipboard owner; read once more
        time.sleep(0.5); key(29, 46); time.sleep(0.8)
        out = subprocess.run(["wl-paste", "--no-newline"], capture_output=True, text=True, env=ENV, timeout=5).stdout
    return out


def clear(target):
    guard(target)
    key(29, 30); time.sleep(0.1); key(14); time.sleep(0.3)  # Ctrl+A, Backspace


def wait_focus(app, before, timeout=25, same_ok=False):
    end = time.time() + timeout
    while time.time() < end:
        now = focus()
        if now[0] == app and (now != before or same_ok):
            time.sleep(1.5)
            if focus() == now: return now
        time.sleep(0.5)
    raise FocusLost(f"{app} window never got focus (now {focus()})")


def im_ensure():
    if subprocess.run(["fcitx5-remote", "-n"], capture_output=True, text=True).stdout.strip() != "openkey":
        subprocess.run(["fcitx5-remote", "-o"]); time.sleep(0.3)
    return subprocess.run(["fcitx5-remote", "-n"], capture_output=True, text=True).stdout.strip()


def record(app, case, expected, actual, note=""):
    ok = actual == expected
    if not ok and AUTOCAP.get(app) and actual and actual == expected[:1].upper() + expected[1:]:
        ok, note = True, (note + " " if note else "") + "(ứng dụng tự viết hoa đầu câu)"

    RESULTS.append(dict(app=app, case=case, expected=expected, actual=actual, ok=ok, note=note))
    print(f"{'PASS' if ok else 'FAIL'} {app:<22} {case:<16} [{actual}]{' ' + note if note else ''}", flush=True)


def run_cases(app, target, read, reset, cases=CASES):
    for label, keys, expected, mode, speed in cases:
        reset(); time.sleep(0.4)
        type_keys(target, keys, mode, speed)
        time.sleep(0.8)
        record(app, label, expected, read())


def gui_app(name, app_id, cmd, settle=2.0, prepare=None, cleanup=None, cases=CASES):
    before = focus()
    proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
    try:
        target = wait_focus(app_id, before)
        time.sleep(settle)
        if prepare: prepare(target)
        target = focus()
        im = im_ensure()
        if im != "openkey": record(name, "im", "openkey", im); return
        run_cases(name, target, lambda: clipboard_text(target), lambda: clear(target), cases)
        clear(target)
    except FocusLost as error:
        record(name, "focus", "ok", str(error))
    finally:
        if cleanup: cleanup(proc)
        else:
            try: os.killpg(proc.pid, 15)
            except (ProcessLookupError, PermissionError): pass
        time.sleep(1.5)


def terminal_app(name, app_id, launch, recorder_mode, rec_out):
    """Terminal: a raw-mode recorder writes each line; nothing is copied from the screen."""
    before = focus()
    proc = launch()
    try:
        target = wait_focus(app_id, before)
        time.sleep(2.0)
        was = subprocess.run(["fcitx5-remote", "-n"], capture_output=True, text=True).stdout.strip()
        im = im_ensure()
        if im != "openkey": record(name, "im", "openkey", im); return
        for label, keys, expected, mode, speed in CASES:
            n0 = open(rec_out).read().count("\nLINE ") if os.path.exists(rec_out) else 0
            type_keys(target, keys + "\n", mode, speed) if mode == "roll" else (type_keys(target, keys, mode, speed), key(28))
            time.sleep(1.0)
            lines = [l for l in open(rec_out).read().split("\n") if l.startswith("LINE ")]
            actual = eval(lines[-1][5:]) if len(lines) > n0 else ""
            record(name, label, expected, actual, recorder_mode)
        guard(target); key(29, 32)  # Ctrl+D ends the recorder
        if was != "openkey": subprocess.run(["fcitx5-remote", "-c"])  # keep the user's remembered English
    except FocusLost as error:
        record(name, "focus", "ok", str(error))
    finally:
        try: os.killpg(proc.pid, 15)
        except (ProcessLookupError, AttributeError): pass
        time.sleep(1.5)


MEMORY = os.path.expanduser("~/.config/fcitx5/conf/openkey-app-memory.conf")


def main(selected):
    # Focusing test windows and forcing OpenKey on rewrites the per-app memory: put it back afterwards.
    saved = open(MEMORY).read() if os.path.exists(MEMORY) else None
    try:
        run(selected)
    finally:
        if saved is not None and open(MEMORY).read() != saved:
            open(MEMORY, "w").write(saved); subprocess.run(["fcitx5-remote", "-r"]); print("app memory restored")


def run(selected):
    tmp = tempfile.mkdtemp(prefix="openkey-desktop-qa-")
    print("work directory:", tmp)
    html = "data:text/html;charset=utf-8,<title>OpenKey QA</title><textarea autofocus style='width:90vw;height:60vh'></textarea>"
    if "text-editor" in selected:
        gui_app("GNOME Text Editor", "org.gnome.TextEditor.desktop", ["gnome-text-editor", "--standalone", "--new-window"])
    if "libreoffice" in selected:
        gui_app("LibreOffice Writer", "libreoffice-writer.desktop",
                ["libreoffice", "--writer", "--norestore", "--nologo", f"-env:UserInstallation=file://{tmp}/lo"], settle=4)
    if "chrome" in selected:
        gui_app("Chrome textarea", "google-chrome.desktop",
                ["google-chrome", f"--user-data-dir={tmp}/chrome", "--no-first-run", "--no-default-browser-check",
                 "--new-window", html], settle=3)
    if "firefox" in selected:
        common = os.path.expanduser("~/snap/firefox/common")
        profile = os.path.join(common, "openkey-qa-profile"); page = os.path.join(common, "openkey-qa.html")
        shutil.rmtree(profile, ignore_errors=True); os.makedirs(profile)
        open(page, "w").write(html.split(",", 1)[1])
        def close_firefox(proc):
            if focus()[0] == "firefox_firefox.desktop": key(56, 62)  # Alt+F4: snap confinement refuses signals
            for _ in range(20):
                if proc.poll() is not None: break
                time.sleep(0.5)
        gui_app("Firefox textarea", "firefox_firefox.desktop",
                ["firefox", "--no-remote", "--profile", profile, "--new-window", "file://" + page], settle=5,
                cleanup=close_firefox)
        shutil.rmtree(profile, ignore_errors=True); os.remove(page)
    if "vscode" in selected:
        work = os.path.join(tmp, "vscode-work"); os.makedirs(work)
        shutil.copy(os.path.join(QA, "rec.py"), os.path.join(work, "r")); os.chmod(os.path.join(work, "r"), 0o755)
        open(os.path.join(work, "a.txt"), "w").write("OPENKEY-QA-MARKER")
        os.makedirs(os.path.join(tmp, "vscode", "User"))
        json.dump({"security.workspace.trust.enabled": False, "editor.accessibilitySupport": "off", "terminal.integrated.cwd": work,
                   "workbench.startupEditor": "none", "terminal.integrated.defaultProfile.linux": "bash"},
                  open(os.path.join(tmp, "vscode", "User", "settings.json"), "w"))
        cmd = ["code", f"--user-data-dir={tmp}/vscode", f"--extensions-dir={tmp}/vscode-ext", "--disable-extensions",
               "--new-window", "--skip-welcome", "--skip-release-notes", work, os.path.join(work, "a.txt")]
        before = focus()
        proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
        try:
            # GetFocus has no per-window id: the marker text proves the QA window.
            time.sleep(8)
            target = wait_focus("com.microsoft.VSCode.desktop", before, timeout=40, same_ok=True)
            time.sleep(2)
            target = focus()
            for attempt in range(4):
                if clipboard_text(target) == "OPENKEY-QA-MARKER": break
                time.sleep(3); target = focus()
            else:
                raise FocusLost("focused VS Code window is not the QA window (marker not found)")
            if im_ensure() == "openkey":
                run_cases("VS Code editor", target, lambda: clipboard_text(target), lambda: clear(target))
                clear(target)
                rec_out = os.path.join(work, "rec.out")
                for index, mode in enumerate(("none", "kitty")):
                    guard(target)
                    if index == 0: key(29, 41)  # Ctrl+` opens the first terminal (cwd = work)
                    else: key(29, 42, 41)  # Ctrl+Shift+` a new one: a fresh TerminalProbe
                    time.sleep(4)
                    if os.path.exists(rec_out): os.remove(rec_out)
                    type_keys(target, "./r " + ("k" if mode == "kitty" else "n") + "\n", "type", 20)
                    time.sleep(2)
                    if not os.path.exists(rec_out):
                        record("VS Code terminal", "recorder/" + mode, "running", "not started"); break
                    for label, keys, expected, m, speed in CASES:
                        n0 = open(rec_out).read().count("\nLINE ") if os.path.exists(rec_out) else 0
                        if m == "roll": type_keys(target, keys + "\n", m, speed)
                        else: type_keys(target, keys, m, speed); key(28)
                        time.sleep(1.0)
                        lines = [l for l in open(rec_out).read().split("\n") if l.startswith("LINE ")]
                        record("VS Code terminal", label + "/" + mode, expected,
                               eval(lines[-1][5:]) if len(lines) > n0 else "")
                    guard(target); key(29, 32); time.sleep(0.5)
        except FocusLost as error:
            record("VS Code", "focus", "ok", str(error))
        finally:
            # `code` hands the window to a detached main process: stop it by its profile path.
            subprocess.run(["pkill", "-f", "^/usr/share/code/code --user-data-dir=" + os.path.join(tmp, "vscode")])
            time.sleep(3)
    if "ptyxis" in selected:
        rec_out = os.path.join(tmp, "ptyxis-rec.out")
        recorder = os.path.join(tmp, "r"); shutil.copy(os.path.join(QA, "rec.py"), recorder)
        terminal_app("Ptyxis", "org.gnome.Ptyxis.desktop",
                     lambda: subprocess.Popen(["ptyxis", "--standalone", "--new-window", "-d", tmp, "-x", f"python3 {recorder} n {rec_out}"],
                                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True),
                     "none", rec_out)
    json.dump(RESULTS, open(os.path.join(tmp, "results.json"), "w"), ensure_ascii=False, indent=1)
    passed = sum(r["ok"] for r in RESULTS)
    print(f"TOTAL {passed}/{len(RESULTS)}")


if __name__ == "__main__":
    main(sys.argv[1:] or ["text-editor", "libreoffice", "chrome", "firefox", "vscode", "ptyxis"])
