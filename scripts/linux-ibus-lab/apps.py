"""Types Vietnamese into one real application and compares what it holds.
Applications: gtk, terminal, chrome, cell, omnibox, firefox, code, code-kitty, writer, overview, arcmenu, switch, electron,
lag-gtk, lag-terminal, lag-chrome, lag-electron, lag-editor, lag-code (the terminal of VS Code): a computer that stutters.
arcmenu needs LAB_ARCMENU, the directory of that extension; it replaces the overview on the Super key.
electron needs LAB_ELECTRON, the directory of an unpacked Electron application such as Discord; a copy of it runs a test page.
firefox needs LAB_FIREFOX, the program of a build from mozilla.org: the snap cannot run here."""
import ast, json, os, re, shutil, subprocess, sys, threading, time
from lab import *

SENTENCES = [("ddang gox tieengs vieejt ", "đang gõ tiếng việt "),
             ("nguwowif ddangw hocj khoong theer gox dduwowcj ", "người đăng học không thể gõ được "),
             ("hoom nay tooi ddi hocj vowis cacs banj ", "hôm nay tôi đi học với các bạn ")]
EDITING = [("tieengs<bs>", "tiến"), ("tieengs<bs><bs><bs><bs><bs>x", "x"), ("vieejt nam<left><left><left>s", "việt snam"),
           ("tieen<left>s", "tiêsn"), ("hoa<left><right>f", "hoaf"), ("chaof, banj! (ok) khoong?", "chào, bạn! (ok) không?"),
           ("a  b   c", "a  b   c"), ("Vieejt NAM Ddaf", "Việt NAM Đà"), ("tieengs<wait><all><bs>vieejt", "việt"),
           ("hello world ", "hello ưỏld "), ("ngay12 thangs3", "ngay12 tháng3"), ("ddoongf  ddeer", "đồng  để"),
           ("aa<wait>a", "aa"), ("toi<wait><home>as", "átoi")]
LINES = [("xin\nchaof\nbanj", "xin\nchào\nbạn")]
results = []
PREEDIT = os.environ.get("LAB_STYLE") == "Preedit" or sys.argv[1] == "firefox"  # always underlined there


def check(name, keys, expected, reset, get, type_it=typed, ms=40, seconds=1.5):
    reset(); type_it(keys, ms); wait(lambda: get() == expected, seconds)
    actual = get(); results.append(actual == expected)
    if actual != expected: print("FAIL", name, type_it.__name__, ms, repr(keys), repr(actual))


def sentences(name, reset, get, end=""):
    for type_it, ms in ((typed, 40), (typed, 12), (rolled, 30), (rolled, 12)):
        for keys, expected in SENTENCES: check(name, keys + end, expected, reset, get, type_it, ms, 3)


def editing(name, reset, get, cases):
    for ms in (60, 15):
        for keys, expected in cases:  # an underlined word reaches the document when End commits it
            check(name, keys + ("<end>" if PREEDIT else ""), expected, reset, get, typed, ms)


def clearing(get):
    def clear(): tap(29, 30); tap(14); wait(lambda: get() == "", 2); time.sleep(0.2)
    return clear


def lag(name, clear, get, end="", app=None, other=None):
    """Hangs of the application, the desktop and the engine while typing and right after a change of
    window, and a busy processor. Counts texts; an underline is allowed, a wrong text is not."""
    app = app or processes[-1].pid; pids = tree(app)
    shell, engine = own("gnome-shell"), [p for p in tree(own("ibus-daemon")[0]) if "--ibus\0" in open(f"/proc/{p}/cmdline").read()]
    assert shell and engine, "nothing to stop"

    def record(label, expected):
        wait(lambda: get() == expected, 4); actual = get(); results.append(actual == expected)
        if not results[-1]: print("FAIL lag", name, label, repr(actual))

    for who, stopped, ms in [("application", pids, ms) for ms in (100, 300, 600, 800)] + [("shell", shell, 300), ("engine", engine, 300)]:
        for start, (keys, expected) in zip((0.1, 0.25, 0.4), SENTENCES):
            clear(); done = threading.Event()

            def stutter():
                time.sleep(start)
                while not done.is_set(): freeze(stopped, ms); time.sleep(0.45)
            thread = threading.Thread(target=stutter); thread.start()
            typed(keys, 40); done.set(); thread.join()
            if end: time.sleep(0.4); typed(end)
            record(f"{who} stops for {ms} ms", expected)
    if other:
        for ms in (100, 200, 300, 500, 800):
            for pause in (0.2, 0.3):  # sooner, the application may hang before it asks for an input method at all
                clear(); change(); time.sleep(0.4); change(); time.sleep(pause)
                thread = threading.Thread(target=freeze, args=(pids, ms)); thread.start(); time.sleep(0.01)
                typed(SENTENCES[0][0], 60); thread.join()
                if end: time.sleep(0.5); typed(end)
                record(f"stops for {ms} ms {pause} s after the change of window", SENTENCES[0][1])
    burners = [subprocess.Popen(["python3", "-c", "while True: pass"]) for _ in range(os.cpu_count())]
    processes.extend(burners)
    try:
        for ms in (40, 12):
            for keys, expected in SENTENCES:
                clear(); typed(keys, ms)
                if end: time.sleep(0.6); typed(end)
                record(f"busy processor {ms} ms", expected)
    finally:
        for burner in burners: burner.kill()


RECORDER = "import sys\nopen(sys.argv[1], 'w').write('READY')\nfor line in sys.stdin: open(sys.argv[1], 'w').write(line)\n"


def gtk():
    out = ROOT + "/field"; get = lambda: read(out)
    run("python3", HERE + "/field.py", out); wait(lambda: get() == ""); ready("org.openkey.Field")
    if LAG: return lag("gtk", clearing(get), get)
    sentences("gtk", clearing(get), get); editing("gtk", clearing(get), get, EDITING + LINES)


def terminal():
    out = ROOT + "/tty"; open(ROOT + "/rec.py", "w").write(RECORDER)
    run("python3", HERE + "/terminal.py", "/usr/bin/python3", ROOT + "/rec.py", out)
    wait(lambda: read(out) == "READY"); ready("org.openkey.Field")
    if LAG: return lag("terminal", lambda: open(out, "w").write("?"), lambda: read(out).rstrip("\n"), "\n")
    sentences("terminal", lambda: open(out, "w").write("?"), lambda: read(out).rstrip("\n"), "\n")


def browser(*extra):
    import web
    run("google-chrome", "--no-first-run", "--no-default-browser-check", "--password-store=basic", "--disable-gpu",
        f"--user-data-dir={ROOT}/chrome", *extra, web.URL)
    wait(lambda: web.state["v"] is not None, 30); ready("google-chrome")
    return web


def field():
    """A second window, to change from."""
    out = ROOT + "/other"; run("python3", HERE + "/field.py", out); wait(lambda: read(out) == ""); ready("org.openkey.Field")


def chrome():
    web = browser()
    if LAG:
        app = processes[-1].pid; field(); change(); time.sleep(0.5)
        get = lambda: (web.state["v"] or "").replace("\xa0", " ").rstrip("\n")
        return lag("chrome", clearing(get), get, app=app, other=True)
    fields("chrome", web)


def firefox():
    import web
    profile = ROOT + "/firefox"; os.makedirs(profile)
    open(profile + "/user.js", "w").write("".join(f'user_pref("{k}", {v});\n' for k, v in (
        ("browser.aboutwelcome.enabled", "false"), ("browser.shell.checkDefaultBrowser", "false"),
        ("datareporting.policy.dataSubmissionEnabled", "false"), ("app.update.auto", "false"), ("beacon.enabled", "true"),
        ("termsofuse.bypassNotification", "true"), ("browser.preonboarding.enabled", "false"))))
    run(os.environ["LAB_FIREFOX"], "--no-remote", "--name", "firefox", "--profile", profile, web.URL)
    wait(lambda: web.state["v"] is not None, 30); ready("firefox")
    fields("firefox", web)


def fields(name, web):
    get = lambda: (web.state["v"] or "").replace("\xa0", " ").rstrip("\n")
    for field in ("textarea", "input", "contenteditable"):
        sentences(field, clearing(get), get)
        if field == "textarea": editing(field, clearing(get), get, EDITING + LINES)
        tap(60); time.sleep(0.5)  # F2: next field


def cell():
    """A selected cell of a spreadsheet in Chrome: every text starts with the cell not being edited."""
    web = browser(); get = lambda: (web.state["v"] or "").replace("\xa0", " ").rstrip("\n")
    for _ in range(4): tap(60); time.sleep(0.4)
    def leave(): tap(107); tap(1); tap(1); wait(lambda: get() == "", 2); time.sleep(0.2)
    sentences("cell", leave, get); editing("cell", leave, get, EDITING[:2] + [("w", "ư"), ("5", "5"), ("aas", "ấ"), ("Ddaf", "Đà"), ("dd<wait>d", "dd")])


def omnibox():
    import web as server
    web = browser(f"--host-resolver-rules=MAP * 127.0.0.1:{server.srv.server_port}")

    def visit(url):  # history, so that the address bar completes what is typed
        web.state["v"] = None; tap(29, 38); time.sleep(0.3); typed(url + "\n", 50)
        wait(lambda: web.state["v"] is not None, 6); time.sleep(0.5)

    for url in ["http://google.com/"] * 3 + ["http://cong.vn/"] * 2: visit(url)

    def get():  # through the clipboard into the page
        tap(111)  # Delete drops a proposed completion, which End would accept
        tap(29, 30); time.sleep(0.1); tap(29, 46); time.sleep(0.2); tap(1); tap(1); time.sleep(0.2)
        for _ in range(4):
            web.state["v"] = None; tap(64); time.sleep(0.25); tap(29, 30); tap(29, 47); time.sleep(0.35)
            if web.state["v"] is not None: return web.state["v"]

    for ms in (40, 12):
        for keys, expected in (("goo", "gô"), ("goos ", "gố "), ("tieengs vieejt", "tiếng việt"),
                               ("coongj hoaf xax hooij chur nghiax", "cộng hoà xã hội chủ nghĩa")):
            tap(29, 38); time.sleep(0.3); typed(keys, ms); time.sleep(0.5)
            actual = get(); results.append(actual == expected)
            if actual != expected: print("FAIL omnibox", ms, repr(keys), repr(actual))


def code(kitty=False, switching=False):
    work, user, tty = ROOT + "/work", ROOT + "/code", ROOT + "/tty"
    os.makedirs(work); os.makedirs(user + "/User"); document = work + "/a.txt"; open(document, "w").close()
    open(ROOT + "/rec.py", "w").write(RECORDER)
    recorder = [os.path.join(HERE, "../linux-desktop-qa/rec.py"), "k"] if kitty else [ROOT + "/rec.py"]
    json.dump({"files.autoSave": "afterDelay", "files.autoSaveDelay": 50, "workbench.startupEditor": "none",
               "security.workspace.trust.enabled": False, "telemetry.telemetryLevel": "off", "update.mode": "none",
               "chat.disableAIFeatures": True, "workbench.secondarySideBar.defaultVisibility": "hidden",
               "editor.accessibilitySupport": "off", "terminal.integrated.defaultProfile.linux": "recorder",
               "terminal.integrated.profiles.linux": {"recorder": {"path": "/usr/bin/python3", "args": recorder + [tty]}}},
              open(user + "/User/settings.json", "w"))
    run("/usr/share/code/code", "--no-sandbox", "--disable-gpu", "--ozone-platform=wayland", "--enable-wayland-ime",
        "--user-data-dir", user, "--extensions-dir", ROOT + "/extensions", "--skip-welcome", "--password-store=basic", document)
    ready("com.microsoft.VSCode"); time.sleep(4); ready("com.microsoft.VSCode")

    def line():
        text = read(tty)
        if not kitty: return text.rstrip("\n")
        found = re.findall(r"^LINE (.*)$", text, re.M)
        return ast.literal_eval(found[-1]) if found else "?"

    forget = lambda: os.truncate(tty, 0) if kitty else open(tty, "w").write("?")
    get = lambda: read(document)
    for _ in range(20):  # the window has the focus before the editor does
        tap(29, 2); typed("x")
        if wait(lambda: get(), 1.5): break
    else: raise SystemExit("the editor never took a key")
    if LAG:
        app = processes[-1].pid
        if LAG == "lag-code": tap(29, 41); wait(lambda: read(tty) is not None); time.sleep(1.5)
        field(); change(); time.sleep(0.5)
        if LAG == "lag-code": tap(28); time.sleep(0.3)  # drops what ready() typed
        return lag("terminal of VS Code", forget, line, "\n", app, True) if LAG == "lag-code" else lag("editor", clearing(get), get, "", app, True)
    if switching: return switch(get, line)
    for turn in ("first", "second"):  # the field is told apart again after each focus change
        sentences(f"editor {turn}", clearing(get), get)
        tap(29, 41); wait(lambda: read(tty) is not None); time.sleep(1.5)
        sentences(f"terminal {turn}", forget, line, "\n")
        tap(29, 2); time.sleep(1)
    if not kitty: editing("editor", clearing(get), get, EDITING)


def preedits():
    """Log every underlined text of the engine."""
    log = ROOT + "/preedit"; address = subprocess.check_output(["ibus", "address"], text=True).strip()
    processes.append(subprocess.Popen(["dbus-monitor", "--address", address, "interface='org.freedesktop.IBus.Engine',member='UpdatePreeditText'"],
                                      stdout=open(log, "w"), stderr=subprocess.DEVNULL))
    return log


def change():
    before = focused(); tap(56, 15); wait(lambda: focused() not in ("", before), 5)


def electron():
    """The first words in an Electron application after Alt+Tab: right and never underlined."""
    import web
    web.HTML = web.HTML.replace(b"a.focus();s('')", b"e.focus();s('')")
    home, out = ROOT + "/electron", ROOT + "/field"
    program = next(name for name in ("Discord", "discord", "electron") if os.path.exists(os.path.join(os.environ["LAB_ELECTRON"], name)))
    shutil.copytree(os.environ["LAB_ELECTRON"], home, ignore=shutil.ignore_patterns("app.asar", "app", "modules", "build_info.json"))
    os.makedirs(home + "/resources/app")
    json.dump({"name": "discord", "desktopName": "discord.desktop", "version": "1.0.0", "main": "main.js"}, open(home + "/resources/app/package.json", "w"))
    open(home + "/resources/app/main.js", "w").write("const {app, BrowserWindow} = require('electron');\n"
        f"app.whenReady().then(() => new BrowserWindow({{width: 900, height: 700}}).loadURL('{web.URL}'));\n")
    run(home + "/" + program, "--no-sandbox", "--disable-gpu", f"--user-data-dir={ROOT}/electron-data")
    wait(lambda: web.state["v"] is not None, 30); ready("discord")
    app = processes[-1].pid; get = lambda: (web.state["v"] or "").replace("\xa0", " ")
    if LAG:
        field(); change(); time.sleep(0.5); plain = lambda: get().rstrip("\n")
        return lag("electron", clearing(plain), plain, app=app, other=True)
    run("python3", HERE + "/field.py", out); wait(lambda: read(out) == ""); ready("org.openkey.Field")
    log = preedits()
    typed("dd"); wait(lambda: read(out), 2); time.sleep(0.5)
    if PREEDIT: results.append("boolean true" in read(log))  # the log works
    for delay, ms in ((0.15, 60), (0.15, 12), (0.3, 60), (0.3, 12), (1, 40), (3, 40)):
        change(); time.sleep(delay); size, past = len(read(log)), get(); keys, expected = SENTENCES[0]
        typed(keys, ms); time.sleep(0.8)
        text = get()[len(past):]; clean = PREEDIT or "boolean true" not in read(log)[size:]
        results.append(text == expected and clean)
        if not results[-1]: print("FAIL electron", delay, ms, repr(text), "" if clean else "underlined")
        change(); time.sleep(0.4)


def switch(editor, line):
    """The first words after Alt+Tab, in the editor and the terminal of VS Code: right and never underlined."""
    out, log = ROOT + "/field", preedits()
    run("python3", HERE + "/field.py", out); wait(lambda: read(out) == ""); ready("org.openkey.Field")

    for place in ("editor", "terminal"):
        if place == "terminal": tap(29, 41); wait(lambda: read(ROOT + "/tty") is not None); time.sleep(1.5)
        else: change(); time.sleep(0.5); clearing(editor)()
        # Sooner than this GNOME may not have named the application yet: a known limit.
        for delay, ms in ((0.15, 60), (0.15, 12), (0.3, 60), (0.3, 12), (1, 40)):
            for target in ("field", place):
                change(); time.sleep(delay); size = len(read(log)); keys, expected = SENTENCES[0]
                past = {"field": lambda: read(out), "editor": editor, "terminal": lambda: ""}[target]()
                typed(keys, ms); time.sleep(0.6)
                if target == "terminal": tap(28); time.sleep(0.3)
                text = {"field": lambda: read(out), "editor": editor, "terminal": line}[target]()[len(past):]
                clean = PREEDIT or "boolean true" not in read(log)[size:]
                results.append(text == expected and clean)
                if not results[-1]: print("FAIL switch", target, delay, ms, repr(text), "" if clean else "underlined")


def writer():
    run("libreoffice", "--writer", "--norestore", "--nologo", f"-env:UserInstallation=file://{ROOT}/office")
    ready("libreoffice"); time.sleep(3)

    def get():
        tap(107); tap(29, 30); time.sleep(0.15); tap(29, 46); time.sleep(0.3)
        try: return subprocess.run(["wl-paste", "-n"], capture_output=True, text=True, timeout=4).stdout.strip().lower()
        except subprocess.TimeoutExpired: return "no clipboard"

    for type_it, ms in ((typed, 40), (typed, 12), (rolled, 30)):
        for keys, expected in SENTENCES:  # Writer capitalizes sentences itself
            tap(29, 30); tap(14); time.sleep(0.4); type_it(keys, ms); time.sleep(0.7)
            actual = get(); results.append(actual == expected.strip())
            if not results[-1]: print("FAIL writer", type_it.__name__, ms, repr(actual))


def overview():
    """The search field of GNOME remembers its own typing mode, apart from the application behind."""
    name, field, out = "org.gnome.Shell.Overview.desktop", "org.openkey.Field.desktop", ROOT + "/field"
    controller = ("org.openkey.IBus", "/controller", "org.openkey.IBus.Controller1")
    get = lambda: read(out)
    run("python3", HERE + "/field.py", out); wait(lambda: get() == ""); ready("org.openkey.Field")

    def expect(label, actual, wanted):
        results.append(actual == wanted)
        if actual != wanted: print("FAIL overview", label, repr(actual), "expected", repr(wanted))

    def mode(): return call(*controller, "CurrentInputMethod").unpack()[0]

    def choose(method): call(*controller, "SetCurrentIM", GLib.Variant("(s)", (method,))); time.sleep(0.3)

    def remembered():
        table = str(call(*controller, "GetConfig", GLib.Variant("(s)", ("openkey://config/application-memory",))))
        rows = re.search(r"'Entries': <'([^']*)'>", table).group(1).split(";")
        return dict(tuple(bytes.fromhex(part).decode() for part in row.split(":")) for row in rows if row)

    def enter():
        tap(125); wait(lambda: focused() == name, 4); time.sleep(0.6); expect("identity", focused(), name)

    def leave():
        for _ in range(4):
            if focused() == field: break
            tap(1); time.sleep(0.7)
        time.sleep(0.8); expect("identity after closing", focused(), field)

    def search(keys):  # what the search field holds, carried over by the clipboard
        typed(keys); time.sleep(0.5)
        tap(107); tap(29, 30); time.sleep(0.1); tap(29, 46); time.sleep(0.3)
        # GNOME loses a letter of the next search when this one ends with a selection. Wait: an End
        # that arrives after Escape changes the workspace.
        tap(107); time.sleep(0.3)
        leave(); clearing(get)(); tap(29, 47); time.sleep(0.4)
        return get()

    enter(); expect("starts like the application", mode(), "openkey")
    for combo in ((29, 57), (29, 42)):  # Control+space and Control+Shift, before the first letter
        for wanted in ("keyboard-us", "openkey"):
            tap(*combo); time.sleep(0.4); expect(f"switching key {combo}", mode(), wanted)
    tap(29, 42); time.sleep(0.4); expect("English by key", search("tieengs"), "tieengs")
    expect("the key left the application alone", mode(), "openkey")
    enter(); expect("English kept", mode(), "keyboard-us")
    tap(29, 57); time.sleep(0.4); expect("Vietnamese by key", search("tieengs vieejt"), "tiếng việt"); enter()
    choose("keyboard-us"); expect("English", search("tieengs vieejt"), "tieengs vieejt")
    expect("the application stays Vietnamese", mode(), "openkey")
    clearing(get)(); typed("tieengs "); time.sleep(0.4); expect("typing in the application", get(), "tiếng ")
    enter(); expect("English again", mode(), "keyboard-us")
    expect("English text again", search("ddang"), "ddang")
    choose("keyboard-us"); enter(); choose("openkey")
    for ms in (40, 12):
        for keys, expected in SENTENCES:
            typed(keys, ms); time.sleep(0.3); expect("Vietnamese", search(""), expected)
            enter(); expect("Vietnamese again", mode(), "openkey")
    leave(); expect("the application stays English", mode(), "keyboard-us")
    table = remembered()
    expect("table", [table.get("gnome:" + key) for key in (name, field)], ["openkey-telex", "keyboard-us"])


LAG = sys.argv[1] if sys.argv[1].startswith("lag-") else ""
APPS = {"lag-gtk": gtk, "lag-terminal": terminal, "lag-chrome": chrome, "lag-electron": electron, "lag-editor": code, "lag-code": code,
        "overview": overview, "arcmenu": overview, "gtk": gtk, "terminal": terminal, "chrome": chrome, "cell": cell, "omnibox": omnibox, "firefox": firefox, "code": code,
        "code-kitty": lambda: code(True), "switch": lambda: code(switching=True), "writer": writer, "electron": electron}
APPS[sys.argv[1]]()
print(f"{sys.argv[1]}: {sum(results)}/{len(results)}")
sys.exit(0 if results and all(results) else 1)
