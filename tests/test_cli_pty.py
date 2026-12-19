"""Run with make test-pty on Linux (Python 3.11+)."""
import os
import pty
import select
import signal
import subprocess
import sys
import termios
import time


def exercise(program, exit_signal=None):
    master, slave = pty.openpty()
    before = termios.tcgetattr(slave)
    termios.tcsetwinsize(slave, (24, 80))
    process = subprocess.Popen([program], stdin=slave, stdout=slave, stderr=slave)

    def expect(suffix, keys=b""):
        if keys:
            os.write(master, keys)
        data = b""
        deadline = time.monotonic() + 3
        while time.monotonic() < deadline:
            if select.select([master], [], [], 0.1)[0]:
                data += os.read(master, 65536)
                if data.endswith(suffix):
                    return
        raise AssertionError((suffix, data[-200:]))

    def resize(rows, cols):
        termios.tcsetwinsize(slave, (rows, cols))
        process.send_signal(signal.SIGWINCH)

    hide = b"\033[?25l"
    show = b"\033[?25h"
    try:
        content = b"\033[24;69HCONTENT MODE"
        layout = b"\033[24;70HLAYOUT MODE"
        left = b"\033[24;1H"
        expect(content + hide)
        assert not (termios.tcgetattr(slave)[3] & termios.ISIG)
        if exit_signal:
            process.send_signal(exit_signal)
            expect(show)
            assert process.wait(timeout=2) == 0
            assert termios.tcgetattr(slave) == before
            return
        # Ctrl+C、Ctrl+Z、Ctrl+\ 不应中断宿主，后续按键仍可正常处理。
        os.write(master, b"\x03\x1a\x1c")
        for _ in range(2):
            expect(layout + left + b"Ctrl+N  new viewport" + hide, b"\x0e")
        expect(content + left + b"Enter  content mode" + hide, b"\r")
        expect(content + left + b"Shift+Tab  switch viewport" + hide, b"\033[Z")
        expect(layout + left + b"Ctrl+P  layout mode" + hide, b"\x10")
        expect(layout + left + b"Ctrl+Up  move viewport up" + hide, b"\033[1;5A")
        expect(layout + left + b"Ctrl+W  extend up" + hide, b"\x17")
        expect(layout + left + b"Ctrl+S  extend down" + hide, b"\x13")
        expect(layout + left + b"Ctrl+F  fullscreen viewport" + hide, b"\x06")
        expect(layout + left + b": \033[24;3H" + show, b":")
        expect(b"qrabcdef\033[24;11H" + show, b"qr\x11abcdef")
        resize(1, 4)
        expect(b"f\033[1;4H" + show)
        resize(1, 1)
        expect(b"\033[1;1H" + show)
        resize(16, 50)
        expect(b"\033[16;40HLAYOUT MODE\033[16;1H: \033[16;3Hqrabcdef\033[16;11H" + show)
        expect(b":  cancel" + hide, b":")
        expect(b": \033[16;3H" + show, b":")
        expect(b"Esc  cancel" + hide, b"\033")
        expect(b"Down  move top down" + hide, b"\033[B")
        expect(b"Closed viewport" + hide, b":close\r")
        expect(b"Ctrl+Q  close viewport" + hide, b"\x11")
        assert process.poll() is None
        expect(b": \033[16;3H" + show, b":")
        expect(show, b"exit\r")
        assert process.wait(timeout=2) == 0
        assert termios.tcgetattr(slave) == before
    finally:
        if process.poll() is None:
            process.kill()
            process.wait()
        os.close(master)
        os.close(slave)


if __name__ == "__main__":
    exercise(sys.argv[1])
    exercise(sys.argv[1], signal.SIGINT)
    exercise(sys.argv[1], signal.SIGTERM)
