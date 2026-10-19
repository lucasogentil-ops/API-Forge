"""Deterministic local transport failures plus reserved .invalid DNS lookup."""
import http.server
import os
import socket
import subprocess
import sys
import threading
import time

class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        if self.path == "/slow":
            time.sleep(1)
        if self.path == "/disconnect":
            self.connection.shutdown(socket.SHUT_RDWR)
            return
        self.send_response(302 if self.path == "/loop" else 500 if self.path == "/error" else 200)
        if self.path == "/loop":
            self.send_header("Location", "/loop")
        body = b"server error" if self.path == "/error" else b"ok"
        self.send_header("Content-Length", "100" if self.path == "/truncated" else str(len(body)))
        self.end_headers()
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
            pass

os.environ["NO_PROXY"] = "*"
os.environ["no_proxy"] = "*"
server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
thread = threading.Thread(target=server.serve_forever, daemon=True)
thread.start()
# Reserve a bound, non-listening port to reliably get connection refusal.
refused = socket.socket()
refused.bind(("127.0.0.1", 0))
base = f"http://127.0.0.1:{server.server_port}"
cases = [
    ("refused", f"http://127.0.0.1:{refused.getsockname()[1]}", 3),
    ("timeout", base + "/slow", 4),
    ("tls", base.replace("http:", "https:") + "/ok", 5),
    ("redirect-loop", base + "/loop", 6),
    ("truncated", base + "/truncated", 7),
    ("disconnect", base + "/disconnect", 7),
    ("malformed", "http://[broken", 1),
    ("unsupported", "file:///not-an-http-url", 1),
    ("dns", "http://api-forge-test.invalid", 2),
    ("http-500", base + "/error", 0),
]
try:
    for name, url, expected in cases:
        subprocess.run([sys.argv[1], url, str(expected), base + "/ok", name], check=True, timeout=10)
        print(f"PASS: {name} and recovery", flush=True)
finally:
    refused.close()
    server.shutdown()
    server.server_close()
    thread.join()
