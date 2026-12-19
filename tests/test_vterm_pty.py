"""Exercise the host CLI, viewport and real shell together on Linux."""
import os
import pty
import select
import subprocess
import sys
import termios
import time


def exercise(program):
    master, slave = pty.openpty()
    termios.tcsetwinsize(slave, (25, 100))
    before = termios.tcgetattr(slave)
    env = dict(os.environ, SHELL="/bin/sh", PS1="", ENV="")
    proc = subprocess.Popen([program], stdin=slave, stdout=slave, stderr=slave, env=env)

    def expect(marker, keys=b""):
        if keys:
            os.write(master, keys)
        data = bytearray()
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline and proc.poll() is None:
            if select.select([master], [], [], 0.1)[0]:
                data.extend(os.read(master, 65536))
                if marker in data:
                    return data
        raise AssertionError((marker, data[-400:]))

    try:
        expect(b"CONTENT MODE")
        expect(b"Open failed", b"\x0e:open vterm /missing/line-shell\r")
        expect(b"Opened payload", b":open vterm\r")
        # Split markers so command echo cannot satisfy the assertions.
        echo = expect(b"typing", b"typing")
        assert b"\033[2J" not in echo and b"CONTENT MODE" not in echo
        assert len(echo) < 1500, len(echo)
        expect(b"firstOK", b"\x15tag=first; printf '%sOK' $tag\r")
        expect(b"Open failed", b"\x10:open vterm\r")
        expect(b"firstAlive", b"\rprintf '%sAlive' $tag\r")
        expect(b"runningX", b"sh -c 'printf running%s X; exec sleep 20'\r")
        os.write(master, b"\x03")
        expect(b"interruptOK", b"printf 'interrupt%s' OK\r")
        expect(b"startedOK", b"printf 'started%s' OK; sleep 0.5; printf 'hidden%s' OK\r")
        expect(b"new viewport", b"\x0e")
        expect(b"Opened payload", b":open vterm /bin/sh\r")
        expect(b"secondOK", b"printf 'second%s' OK\r")
        # 后台输出不得穿透完全覆盖的前景。关闭上层后立刻看到后台结果。
        deadline = time.monotonic() + 0.8
        while time.monotonic() < deadline:
            if select.select([master], [], [], 0.05)[0]:
                assert b"hiddenOK" not in os.read(master, 65536)
        expect(b"hiddenOK", b"\x11")
        expect(b"firstBack", b"printf '%sBack' $tag\r")
        os.write(master, b"\x10:exit\r")
        assert proc.wait(timeout=3) == 0
        assert termios.tcgetattr(slave) == before
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait()
        os.close(master)
        os.close(slave)


if __name__ == "__main__":
    exercise(sys.argv[1])
