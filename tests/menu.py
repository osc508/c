"""Runs the ncurses example in a pretend terminal: python3 tests/menu.py build/menu"""

import base64
import fcntl
import json
import os
import pty
import re
import select
import signal
import struct
import sys
import termios
import time

pid, terminal = pty.fork()
if pid == 0:
    os.environ["TERM"] = "xterm-256color"
    os.execv(sys.argv[1], sys.argv[1:])

output = b""


def fail(what):
    os.kill(pid, signal.SIGKILL)
    sys.exit(f"menu: {what}\n{output!r}")


def wait_for(pattern):
    """Reads what the program writes until some of it matches, and drops it up to there."""
    global output
    end = time.monotonic() + 5
    while not (found := re.search(pattern, output, re.S)):
        if not select.select([terminal], [], [], max(0, end - time.monotonic()))[0]:
            fail(f"never wrote {pattern!r}")
        try:
            output += os.read(terminal, 65536)
        except OSError:  # Linux says this at the end
            fail(f"ended without writing {pattern!r}")
    output = output[found.end() :]
    return found


def update():
    payload = b""
    more = True
    while more:
        chunk = wait_for(rb"\x1b\]508;t=update([^;]*);([^\x1b]*)\x1b\\")
        payload += chunk[2]
        more = b":m=1" in chunk[1]
    return json.loads(base64.b64decode(payload + b"==="))


def label(tree, node):
    return next(each.get("label") for each in tree["nodes"] if each["id"] == node)


fcntl.ioctl(terminal, termios.TIOCSWINSZ, struct.pack("4H", 24, 80, 0, 0))
wait_for(rb"\x1b\[\?2508\$p\x1b\[c")
os.write(terminal, b"\x1b[?2508;2$y\x1b[?62;22c")
wait_for(rb"\x1b\[\?2508")
os.write(terminal, b"\x1b[?508;2y")
tree = update()
if label(tree, tree["focus"]) != "Apples":
    fail(f"started on {tree}")

# A message that arrives in pieces, with the window resized halfway through it.
click = b"\x1b[?508;4;0;%d;1y" % next(each["id"] for each in tree["nodes"] if each.get("label") == "Cherries")
os.write(terminal, click[:6])
time.sleep(0.1)
fcntl.ioctl(terminal, termios.TIOCSWINSZ, struct.pack("4H", 30, 90, 0, 0))
time.sleep(0.1)
os.write(terminal, click[6:])
tree = update()
if label(tree, tree["focus"]) != "Cherries":
    fail(f"a click led to {tree}")

# A key still is a key, and choosing the item prints it.
os.write(terminal, b"\x1bOB\n")
tree = update()
if label(tree, tree["focus"]) != "Dates":
    fail(f"the down arrow led to {tree}")
wait_for(rb"\x1b\[\?2508l\x1b\[c")
os.write(terminal, b"\x1b[?62;22c")
wait_for(rb"Dates\r\n")
if os.waitstatus_to_exitcode(os.waitpid(pid, 0)[1]) != 0:
    fail("failed")
print("menu: passed")
