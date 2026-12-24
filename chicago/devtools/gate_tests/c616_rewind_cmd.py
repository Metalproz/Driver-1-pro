import json, socket
def tcp(port, **kw):
    c = socket.create_connection(("127.0.0.1", port), timeout=60); c.sendall((json.dumps(kw) + "\n").encode()); b = b""
    while not b.endswith(b"\n"):
        d = c.recv(1 << 20)
        if not d: break
        b += d
    c.close(); return json.loads(b.decode().splitlines()[0])
def go(port, back):
    n = tcp(port, cmd="rewind", op="cancel", id=1).get("count", 0); return tcp(port, cmd="rewind", op="go", delta=-min(back, max(1, n - 1)), id=2)
