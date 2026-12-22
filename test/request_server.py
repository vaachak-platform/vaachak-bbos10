#!/usr/bin/env python3
"""A small HTTPS server for test/engine-extras.sh. Usage: request_server.py <dir>
with ca.pem and key.pem in it; writes the port it listens on to <dir>/port."""
import http.server
import os
import ssl
import sys

work = sys.argv[1]


class Handler(http.server.BaseHTTPRequestHandler):
    def do_POST(self):
        body = self.rfile.read(int(self.headers["Content-Length"]))
        answers = {
            "/echo": (200, b"POST " + self.headers.get("x-key", "").encode() + b" " + body),
            "/refused": (403, b"no such key"),
            "/moved": (302, b""),
            "/large": (200, b"x" * 200000),
        }
        status, answer = answers[self.path]
        self.send_response(status)
        if status == 302:
            self.send_header("Location", "/echo")
        self.send_header("Content-Length", str(len(answer)))
        self.end_headers()
        try:
            self.wfile.write(answer)
        except OSError:
            pass  # the client stops reading an answer that is too large

    def log_message(self, *args):
        pass


server = http.server.HTTPServer(("localhost", 0), Handler)
context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
context.load_cert_chain(os.path.join(work, "ca.pem"), os.path.join(work, "key.pem"))
# Each handshake happens on its own connection, so a refused one is only that.
server.socket = context.wrap_socket(server.socket, server_side=True)
with open(os.path.join(work, "port.new"), "w") as f:
    f.write(str(server.server_port))
os.rename(os.path.join(work, "port.new"), os.path.join(work, "port"))
server.serve_forever()
