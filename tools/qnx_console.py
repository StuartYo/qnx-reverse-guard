#!/usr/bin/env python3
"""Run shell commands on the QNX QEMU serial console (a root shell in the
quick start image) through the QEMU chardev unix socket.

  python3 tools/qnx_console.py /tmp/qnx-serial.sock 'uname -a' ['pidin info' ...]

Each command's output is printed between markers, so the caller gets only
what the command wrote. Exit status 1 if the console does not answer.
"""
import socket
import sys
import time
import uuid


def run(sock, cmd, timeout=60.0):
    tag = uuid.uuid4().hex[:8]
    begin, end = f"RG_BEGIN_{tag}", f"RG_END_{tag}"
    # The markers are built by the shell, so the echoed command line itself
    # never matches them.
    line = f"echo RG_BEGIN_{tag[:4]}''{tag[4:]}; {cmd}; echo RG_END_{tag[:4]}''{tag[4:]}\n"
    sock.sendall(line.encode())
    buf = b""
    t0 = time.time()
    while time.time() - t0 < timeout:
        try:
            chunk = sock.recv(65536)
        except socket.timeout:
            continue
        if not chunk:
            break
        buf += chunk
        text = buf.decode("utf-8", "replace")
        i = text.find(begin + "\r\n")
        if i < 0:
            i = text.find(begin + "\n")
        j = text.find(end, i + 1) if i >= 0 else -1
        if i >= 0 and j >= 0:
            body = text[text.index("\n", i) + 1:j]
            return body.replace("\r\n", "\n")
    return None


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.connect(argv[0])
    s.settimeout(0.5)
    s.sendall(b"\n")
    time.sleep(0.5)
    try:
        while s.recv(65536):
            pass
    except socket.timeout:
        pass
    rc = 0
    for cmd in argv[1:]:
        out = run(s, cmd)
        if out is None:
            print(f"[console: no answer to {cmd!r}]", file=sys.stderr)
            rc = 1
        else:
            sys.stdout.write(out)
    s.close()
    return rc


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
