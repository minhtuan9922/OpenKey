"""Keyboard, focus and settings of the private session started by session.sh."""
import atexit, os, signal, subprocess, sys, time
from gi.repository import Gio, GLib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.environ["LAB_ROOT"]
bus = Gio.bus_get_sync(Gio.BusType.SESSION)


def call(dest, path, interface, method, arguments=None):
    return bus.call_sync(dest, path, interface, method, arguments, None, 0, 5000, None)


RD = "org.gnome.Mutter.RemoteDesktop"
session = call(RD, "/org/gnome/Mutter/RemoteDesktop", RD, "CreateSession").unpack()[0]
call(RD, session, RD + ".Session", "Start")

CODES = dict(zip("1234567890", range(2, 12)))
for row, first in (("qwertyuiop", 16), ("asdfghjkl", 30), ("zxcvbnm", 44)):
    for i, ch in enumerate(row): CODES[ch] = first + i
CODES.update({" ": 57, "\n": 28, ".": 52, "/": 53, ",": 51, "-": 12, "(": (42, 10), ")": (42, 11), "?": (42, 53), "!": (42, 2), ":": (42, 39)})
KEYS = {"<bs>": 14, "<left>": 105, "<right>": 106, "<home>": 102, "<end>": 107, "<all>": (29, 30), "<wait>": None}


def raw(code, down):  # never waits for the answer: a person keeps typing while the desktop hangs
    bus.call(RD, session, RD + ".Session", "NotifyKeyboardKeycode", GLib.Variant("(ub)", (code, down)), None, 0, 5000, None, None)
    bus.flush_sync()


def tap(*codes):  # evdev codes, released in reverse order
    for code in codes: raw(code, True)
    for code in reversed(codes): raw(code, False)


def tokens(text):
    while text:
        name = next((k for k in KEYS if text.startswith(k)), text[0])
        code = KEYS[name] if name in KEYS else CODES.get(name) or (42, CODES[name.lower()])
        yield code if isinstance(code, tuple) or code is None else (code,)
        text = text[len(name):]


def typed(text, ms=40):
    for combo in tokens(text):
        if combo is None: time.sleep(0.4); continue
        tap(*combo); time.sleep(ms / 1000)


def rolled(text, ms=30):  # the next key goes down before the previous one is up
    held = None
    for ch in text:
        code = CODES[ch]
        if held == code: raw(held, False); held = None
        raw(code, True)
        if held: raw(held, False)
        held = code; time.sleep(ms / 1000)
    if held: raw(held, False)


def read(path):
    try: return open(path).read()
    except FileNotFoundError: return None


def wait(condition, seconds=15):
    end = time.time() + seconds
    while time.time() < end:
        if condition(): return True
        time.sleep(0.05)
    return False


processes = []
atexit.register(lambda: [p.terminate() for p in processes])  # also when a check gives up


def run(*command):
    processes.append(subprocess.Popen(command, stdout=open(ROOT + "/app.log", "a"), stderr=subprocess.STDOUT))


def tree(pid):
    """A process of this lab and everything it started."""
    parents = {}
    for entry in filter(str.isdigit, os.listdir("/proc")):
        try: parents.setdefault(int(open(f"/proc/{entry}/stat").read().rsplit(")", 1)[1].split()[1]), []).append(int(entry))
        except OSError: pass
    found = [pid]
    for parent in found: found += parents.get(parent, [])
    return found


def own(name):
    """The processes of this lab whose program has this name."""
    found = []
    for entry in filter(str.isdigit, os.listdir("/proc")):
        try:
            if f"LAB_ROOT={ROOT}\0" in open(f"/proc/{entry}/environ").read() and os.readlink(f"/proc/{entry}/exe").split("/")[-1] == name: found.append(int(entry))
        except OSError: pass
    return found


def freeze(pids, ms):
    """Stop these processes for a while, as when a computer stutters."""
    stopped = []
    try:
        for pid in pids:
            try: os.kill(pid, signal.SIGSTOP); stopped.append(pid)
            except ProcessLookupError: pass
        time.sleep(ms / 1000)
    finally:
        for pid in stopped:
            try: os.kill(pid, signal.SIGCONT)
            except ProcessLookupError: pass


def focused():
    return call("org.gnome.Shell", "/org/openkey/FocusedApplication", "org.openkey.FocusedApplication1", "GetFocus").unpack()[0]


def ready(application, seconds=40):
    """Leave the start-up overview and wait until the application keeps the focus."""
    end = time.time() + seconds
    while time.time() < end:
        if focused().startswith(application):
            time.sleep(1.5)
            if focused().startswith(application): return
            continue
        tap(1); time.sleep(0.6)
    raise SystemExit(f"{application} never got the focus (now {focused()!r})")
