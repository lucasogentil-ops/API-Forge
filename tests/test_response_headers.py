"""Run against a deterministic local server; pass the test executable path."""
import os
import http.server
import subprocess
import sys
import threading

class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *_):
        pass

    def do_POST(self):
        body = self.rfile.read(int(self.headers.get("Content-Length", "0")))
        if body != b'{"hello":"world"}' or self.headers.get("Content-Type") != ("application/vnd.forge+json" if "override" in self.path else "application/json"):
            self.send_error(400)
            return
        self.do_GET()

    def do_GET(self):
        if self.path.startswith("/custom-"):
            expected = {"X-Forge-Test": "journal", "Accept": "application/json",
                        "Authorization": "Bearer sample:token", "X-Empty": ""}
            if (any(self.headers.get(k) != v for k, v in expected.items()) or
                    self.headers.get_all("X-Repeat") != ["one", "two"] or
                    ("post" in self.path and len(self.headers.get_all("Content-Type", [])) != 1)):
                self.send_error(400, "Custom headers missing or incorrect")
                return
        if self.path == "/redirect":
            self.send_response(302)
            self.send_header("Location", "/get")
            self.send_header("X-Redirect-Only", "discard-me")
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        if self.path == "/informational":
            self.wfile.write(b"HTTP/1.1 100 Continue\r\nX-Interim: yes\r\n\r\n")
        status = 404 if self.path == "/error" else 204 if self.path == "/empty" else 200
        body = b"" if status == 204 else b'{"ok":true}'
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Set-Cookie", "first=1")
        self.send_header("Set-Cookie", "second=2")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

os.environ["NO_PROXY"] = "127.0.0.1,localhost"
os.environ["no_proxy"] = "127.0.0.1,localhost"

server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
thread = threading.Thread(target=server.serve_forever, daemon=True)
thread.start()
try:
    cases = ("custom-get", "custom-post", "custom-post-override",
             "custom-async-get", "custom-async-post-override") if len(sys.argv) > 2 else (
             "get", "post", "redirect", "error", "empty", "informational")
    for case in cases:
        subprocess.run([sys.argv[1], f"http://127.0.0.1:{server.server_port}/{case}", case], check=True)
        print(f"PASS: {case}", flush=True)
finally:
    server.shutdown()
    server.server_close()
    thread.join()
