#!/usr/bin/env python3
# Raw-mode line recorder. argv[1]: k = kitty keyboard protocol (CSI > 1 u, like Claude Code), n = plain.
# argv[2]: output file (default rec.out beside this script). DEL/BS erase, Enter logs, Ctrl+D exits.
import os, sys, tty, termios
mode = sys.argv[1] if len(sys.argv) > 1 else "n"
out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "rec.out")
fd = sys.stdin.fileno(); old = termios.tcgetattr(fd); tty.setraw(fd)
sys.stdout.write(("\x1b[>1u" if mode == "k" else "") + "recording (" + mode + ")\r\n"); sys.stdout.flush()
buf = []; raw = bytearray()
try:
    with open(out, "a", encoding="utf-8") as f:
        while True:
            b = os.read(fd, 64)
            if not b or b == b"\x04": break
            raw += b
            for ch in b.decode("utf-8", "replace"):
                if ch in "\x7f\x08":
                    if buf: buf.pop()
                elif ch in "\r\n":
                    f.write("LINE %r\nRAW  %s\n" % ("".join(buf), raw.hex(" "))); f.flush(); buf = []; raw = bytearray()
                elif ch >= " ": buf.append(ch)
            sys.stdout.write("\r\x1b[K> " + "".join(buf)); sys.stdout.flush()
finally:
    sys.stdout.write("\x1b[<u"); sys.stdout.flush(); termios.tcsetattr(fd, termios.TCSADRAIN, old)
