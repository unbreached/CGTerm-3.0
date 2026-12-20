"""Check the real requests against a disposable device on localhost."""
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
import os
import json
import socket
import subprocess
import sys
import tempfile
import threading

version = "/v1/version"
ok = b'{"errors": []}'
payload = b"\x01\x08\x00binary\x00\xff"
expected = [
    (version, 200, b'{"version":"1.0", "errors": [ ]}'),
    *[(f"/v1/drives/{drive}:mount?type=d64&mode=readonly", 200,
       b'{"file":"cgterm.d64","Subsys":3,"errors":[]}') for drive in "ab"],
    *[("/v1/runners:" + cmd, 200, ok) for cmd in ("load_prg", "run_prg", "sidplay", "modplay")],
    ("/v1/runners:load_prg", 200, ok, b"\x01" * 600),
    ("/v1/runners:sidplay", 200, ok, b"PSID" + b"\x02" * 596),
    ("/v1/runners:modplay", 200, ok, b"\x03" * 600),
    (version, 403, b'{"errors":["Forbidden"]}'),
    (version, 302, ok),
    (version, 200, b'{"errors":["not available"]}'),
    (version, 200, b'{"version":"1.0"}'),
    (version, 200, b'{"version":"1.0","errors":[],"errors":["busy"]}'),
    (version, 200, b"x" * 8192),
]


class Device(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        path, code, body, *data = expected.pop(0)
        assert self.path == path and self.headers["X-Password"] == "test"
        assert self.command == ("GET" if path == version else "POST")
        if self.command == "POST":
            assert self.headers["Content-Type"] == "application/octet-stream"
            assert 'filename="cgterm.' in self.headers["Content-Disposition"]
            assert self.rfile.read(int(self.headers["Content-Length"])) == (data[0] if data else payload)
        self.send_response(code)
        if code == 302:
            self.send_header("Location", "/unexpected")
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    do_POST = do_GET


def identify(sock):
    request, client = sock.recvfrom(128)
    assert request.startswith(b"jsoncg")
    reply = dict(product="Ultimate 64", hostname="Desk", your_string=request[4:].decode())
    sock.sendto(json.dumps(reply).encode(), client)


with HTTPServer(("127.0.0.1", 0), Device) as server, tempfile.TemporaryDirectory() as folder, \
        socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as ident:
    ident.bind(("127.0.0.1", 0))
    threading.Thread(target=identify, args=(ident,), daemon=True).start()
    for name in ("my disk.D64", "demo.prg", "song.sid", "song.mod"):
        (Path(folder) / name).write_bytes(payload)
    (Path(folder) / "too-large.prg").write_bytes(b"x" * 65539)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        subprocess.run([sys.argv[1], f"127.0.0.1:{server.server_port}", folder],
                       env=dict(os.environ, CGTERM_TEST_IDENT_PORT=str(ident.getsockname()[1]),
                                http_proxy="http://127.0.0.1:1", no_proxy=""),
                       timeout=20, check=True)
        assert not expected
    finally:
        server.shutdown()
        thread.join()
