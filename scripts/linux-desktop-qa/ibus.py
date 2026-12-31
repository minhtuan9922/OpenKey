#!/usr/bin/env python3
"""Desktop QA of the IBus edition: Super key, tray menu, per-application memory, search field.

    python3 scripts/linux-desktop-qa/ibus.py [super tray memory overview]
Same requirements and safety rules as qa.py (hands off keyboard and mouse). Uses its own
Text Editor and LibreOffice windows; close your own windows of these two applications first.
Settings, the typing method and the remembered applications are put back afterwards.
"""
import os, re, signal, subprocess, sys, tempfile, time
import qa

ADDON, MEMORY = "openkey://config/addon", "openkey://config/application-memory"
OVERVIEW = "org.gnome.Shell.Overview.desktop"
EDITOR, WRITER = "org.gnome.TextEditor.desktop", "libreoffice-writer.desktop"
KEPT = ("InputType", "RememberInputMethodPerApplication", "UseGnomeApplicationIdentity")
GLOBAL = "openkey://config/global"
CODES = {"control": 29, "shift": 42, "alt": 56, "super": 125, "space": 57, "shift_l": 42, "control_l": 29, "alt_l": 56, "shift_r": 54}
results, started = [], []


def toggle(target):
    """Press the user's own key for switching between Vietnamese and English."""
    keys = re.search(r"'TriggerKeys': <\{'0': <'([^']+)'", qa.ibus_call("GetConfig", GLOBAL))
    names = keys.group(1).lower().split("+") if keys else []
    if not names or any(name not in CODES for name in names): raise RuntimeError(f"Cannot press the switching key {names}")
    qa.guard(target); qa.key(*[CODES[name] for name in names]); time.sleep(1.2)


def config(uri, name):
    found = re.search(rf"'{name}': <'([^']*)'>", qa.ibus_call("GetConfig", uri))
    if not found: raise RuntimeError(f"OpenKey does not report {name}")
    return found.group(1)


def configure(uri, **values):
    qa.ibus_call("SetConfig", uri, "<{" + ", ".join(f"'{k}': <'{v}'>" for k, v in values.items()) + "}>")


def report(name, ok, detail=""):
    results.append(ok)
    print("PASS" if ok else "FAIL", name, detail, flush=True)


def start(app, command, timeout=25):
    before = qa.focus()
    started.append(subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True))
    target = qa.wait_focus(app, before, timeout)
    time.sleep(1)
    if qa.im_ensure() != "openkey": raise RuntimeError("OpenKey is not the active input source")
    return target


def stop_started():
    while started:
        try: os.killpg(started.pop().pid, signal.SIGTERM)
        except ProcessLookupError: pass
    time.sleep(1)


def editor():
    return start(EDITOR, ["gnome-text-editor", "--standalone", "--new-window"])


def check(name, target, keys, expected, english=False):
    current = qa.ibus_call("CurrentInputMethod").strip("(',)")
    qa.clear(target); qa.type_keys(target, keys); time.sleep(0.3)
    actual = qa.clipboard_text(target).strip()
    report(name, actual == expected and current == ("keyboard-us" if english else "openkey"), f"{actual!r} {current}")


def super_key():
    target = editor()
    for i in range(5):
        qa.clear(target); time.sleep(0.3); qa.type_keys(target, "tooi vieejt"); time.sleep(0.3)
        qa.guard(target)
        qa.key(125); time.sleep(1.2); qa.key(125); time.sleep(1.2)  # overview, and back
        actual = qa.clipboard_text(target).strip()
        report(f"Super keeps the underlined word {i + 1}", actual == "tôi việt", repr(actual))
    qa.clear(target)


def tray():
    pid = subprocess.check_output(["pgrep", "-u", str(os.getuid()), "-f", "openkey-service --run-tray"], text=True).split()[0]
    names = subprocess.check_output(["busctl", "--user", "list"], text=True).splitlines()
    owner = next(line.split()[0] for line in names if line.split()[1:2] == [pid])

    def click(item):
        subprocess.run(["busctl", "--user", "call", owner, "/Menu", "com.canonical.dbusmenu", "Event", "isvu",
                        str(item), "clicked", "s", "", "0"], check=True, stdout=subprocess.DEVNULL)
        time.sleep(1.5)

    target = editor()
    for item, name, keys in ((910, "Telex", "tieengs"), (911, "VNI", "tie6ng1"), (912, "Simple Telex 1", "tieengs"),
                             (913, "Simple Telex 2", "tieengs")):
        click(item); check("tray: " + name, target, keys, "tiếng")
    click(920); check("tray: English", target, "tieengs", "tieengs", english=True)
    click(910)
    for english in (True, False):
        toggle(target)
        check("switching key: " + ("off" if english else "on"), target, "tieengs", "tieengs" if english else "tiếng", english)
    qa.clear(target)
    running = lambda: set(subprocess.run(["pgrep", "-u", str(os.getuid()), "-f", "^/usr/bin/openkey-settings"],
                                         capture_output=True, text=True).stdout.split())
    before = running()
    if before:
        print("SKIP tray: opens settings (a settings window is already open)")
        return
    for item, name in ((1000, "settings"), (990, "macros"), (1010, "about")):
        click(item); time.sleep(1.5)
        report(f"tray: opens {name}", qa.focus()[0] == "org.openkey.Settings.desktop")
    for process in running(): os.kill(int(process), signal.SIGTERM)


def identified(app):
    """Wait until OpenKey knows the focused application; an earlier choice is not remembered."""
    end = time.time() + 3
    while config(MEMORY, "CurrentApplication") != "gnome:" + app:
        if time.time() > end: raise RuntimeError(f"{app} was not identified")
        time.sleep(0.05)


def memory(tmp):
    configure(ADDON, InputType="Telex", RememberInputMethodPerApplication="True", UseGnomeApplicationIdentity="True")

    def switch(app):
        before = qa.focus()
        qa.key(56, 15)  # Alt+Tab
        return qa.wait_focus(app, before)

    editor()
    writer = start(WRITER, ["libreoffice", "--writer", "--norestore", "--nologo", f"-env:UserInstallation=file://{tmp}/lo"], 40)
    identified(WRITER); toggle(writer)
    check("memory: Writer set to English", writer, "tieengs", "tieengs", english=True)
    check("memory: Editor still Vietnamese", target := switch(EDITOR), "tieengs", "tiếng")
    identified(EDITOR); configure(ADDON, InputType="VNI"); time.sleep(0.5)
    check("memory: Editor set to VNI", target, "tie6ng1", "tiếng")
    check("memory: Writer back to English", writer := switch(WRITER), "tieengs", "tieengs", english=True)
    identified(WRITER); toggle(writer); configure(ADDON, InputType="Telex"); time.sleep(0.5)
    check("memory: Writer set to Telex", writer, "tieengs", "tiếng")
    check("memory: Editor back to VNI", switch(EDITOR), "tie6ng1", "tiếng")
    check("memory: Writer back to Telex", switch(WRITER), "tieengs", "tiếng")


def overview():
    """The search field of the Super key keeps its own mode, apart from the application behind."""
    configure(ADDON, InputType="Telex", RememberInputMethodPerApplication="True", UseGnomeApplicationIdentity="True")
    target = editor()
    # The memory case leaves the Editor on VNI, which comes back with its focus.
    identified(EDITOR); qa.im_set(True); configure(ADDON, InputType="Telex"); time.sleep(0.5)
    vietnamese = lambda: qa.ibus_call("CurrentInputMethod") == "('openkey',)"

    def enter():
        qa.guard(target); qa.key(125)
        search = qa.wait_focus(OVERVIEW, target, 4)
        return search

    def leave():
        for _ in range(4):
            if qa.focus()[0] != OVERVIEW: break
            qa.key(1); time.sleep(0.7)
        time.sleep(0.8); qa.guard(target)

    def searched(name, search, keys, expected, mode="type", speed=40):
        try:
            qa.type_keys(search, keys, mode, speed); time.sleep(0.5)
            qa.key(107); qa.key(29, 30); time.sleep(0.1); qa.key(29, 46); time.sleep(0.4)
            # GNOME loses a letter of the next search when this one ends with a selection. Wait: an End
            # that arrives after Escape changes the workspace.
            qa.key(107); time.sleep(0.3)
        finally:
            leave()
        actual = subprocess.run(["wl-paste", "--no-newline"], capture_output=True, text=True, timeout=5).stdout
        report("overview: " + name, actual == expected, repr(actual))

    try:
        search = enter()
        if vietnamese(): toggle(search)
        report("overview: switching key before typing", not vietnamese())
        qa.im_set(False); time.sleep(0.3)
        searched("English", search, "tieengs vieejt", "tieengs vieejt")
        check("overview: Editor stays Vietnamese", target, "tieengs", "tiếng")
        search = enter(); report("overview: English again", not vietnamese())
        searched("English text again", search, "ddang", "ddang")
        toggle(target); check("overview: Editor set to English", target, "tieengs", "tieengs", english=True)
        search = enter(); qa.im_set(True); time.sleep(0.3)
        for i, (label, keys, expected, mode, speed) in enumerate(qa.CASES):
            if i: search = enter()
            report("overview: Vietnamese kept", vietnamese())
            searched(label, search, keys, expected, mode, speed)
        check("overview: Editor stays English", target, "tieengs", "tieengs", english=True)
    finally:
        if qa.focus()[0] == OVERVIEW: leave()
    qa.clear(target)


def main(selected):
    if not qa.IBUS: sys.exit("The IBus edition of OpenKey is not running.")
    settings = {name: config(ADDON, name) for name in KEPT}
    remembered = config(MEMORY, "Entries")
    vietnamese = qa.ibus_call("CurrentInputMethod") == "('openkey',)"
    clip = subprocess.run(["wl-paste", "--no-newline", "--type", "text"], capture_output=True)
    with tempfile.TemporaryDirectory(prefix="openkey-desktop-qa-", ignore_cleanup_errors=True) as tmp:
        try:
            configure(ADDON, RememberInputMethodPerApplication="False")  # only the memory case turns it on
            for name, case in (("super", super_key), ("tray", tray), ("memory", lambda: memory(tmp)), ("overview", overview)):
                if name not in selected: continue
                try: case()
                except (qa.FocusLost, RuntimeError) as error: report(name, False, str(error))
                finally: stop_started()
        finally:
            configure(ADDON, **settings)
            qa.im_set(vietnamese)
            now = config(MEMORY, "Entries")
            if now != remembered: configure(MEMORY, ExpectedEntries=now, Entries=remembered)
            if clip.returncode == 0:
                subprocess.run(["wl-copy"], input=clip.stdout, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    print(f"{sum(results)}/{len(results)} passed")
    return 0 if results and all(results) else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:] or ["super", "tray", "memory", "overview"]))
