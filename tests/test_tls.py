"""Ephemeral loopback certificates. The test binary alone accepts a custom CA."""
import os
from pathlib import Path
import socket
import ssl
import subprocess
import sys
import tempfile


def session(directory, identity, trusted, succeeds):
    key, cert = directory / "key.pem", directory / "cert.pem"
    config = directory / "cert.conf"
    config.write_text("[req]\nprompt=no\ndistinguished_name=subject\nx509_extensions=ext\n"
                      "[subject]\nCN=localhost\n[ext]\nbasicConstraints=critical,CA:TRUE\n"
                      "subjectAltName=IP:" + identity + "\n")
    subprocess.run(["openssl", "req", "-x509", "-nodes", "-newkey", "rsa:2048",
                    "-days", "1", "-config", config, "-keyout", key, "-out", cert],
                   stderr=subprocess.PIPE, check=True)
    env = os.environ.copy()
    env.pop("CGTERM_TEST_CA", None)
    if trusted:
        env["CGTERM_TEST_CA"] = str(cert)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(cert, key)
    with socket.socket() as listener:
        listener.bind(("127.0.0.1", 0))
        listener.listen()
        listener.settimeout(8)
        client = subprocess.Popen([sys.argv[1], str(listener.getsockname()[1]),
                                   str(int(succeeds))], env=env)
        try:
            raw, _ = listener.accept()
            with raw:
                raw.settimeout(8)
                try:
                    with context.wrap_socket(raw, server_side=True) as peer:
                        if succeeds:
                            assert peer.recv(1) == b"A"
                            peer.sendall(b"Z")
                        else:
                            assert not peer.recv(1)
                # Rejection may close the socket while OpenSSL is still
                # writing a TLS session ticket during the server's read.
                except (ssl.SSLError, ConnectionResetError, BrokenPipeError):
                    if succeeds:
                        raise
            assert client.wait(timeout=10) == 0
            listener.setblocking(False)
            try:
                listener.accept()
            except BlockingIOError:
                pass
            else:
                raise AssertionError("Unexpected second connection")
        finally:
            if client.poll() is None:
                client.kill()
                client.wait()


with tempfile.TemporaryDirectory() as tmp:
    session(Path(tmp), "127.0.0.1", True, True)
    session(Path(tmp), "127.0.0.1", False, False)
    session(Path(tmp), "127.0.0.2", True, False)
print("TLS loopback passed, including untrusted and wrong-host certificates without fallback")
