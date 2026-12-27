"""Exercise the native reader against a loopback HTTP server."""

from collections import defaultdict
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import subprocess
import sys
import threading


media = Path(__file__).with_name("fixtures").joinpath("av.mp4").read_bytes()
requests = defaultdict(list)
finished = threading.Event()


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        start = int(self.headers.get("Range", "bytes=0-").split("=")[1].split("-")[0])
        history = requests[self.path]
        history.append(start)
        if self.path == "/stall":
            finished.wait(35)
            return
        if self.path == "/missing":
            self.send_error(404)
            return
        if self.path == "/busy" or (self.path == "/retry" and len(history) == 1):
            self.send_error(503)
            return
        self.send_response(206 if "Range" in self.headers else 200)
        self.send_header("Accept-Ranges", "bytes")
        self.send_header("Content-Length", str(len(media) - start))
        if "Range" in self.headers:
            self.send_header("Content-Range", f"bytes {start}-{len(media)-1}/{len(media)}")
        self.end_headers()
        end = 1024 if self.path == "/drop" and len(history) == 1 else len(media)
        self.wfile.write(media[start:end])


def check(path, expected, mode="inspect", timeout=10):
    url = f"http://127.0.0.1:{server.server_port}/{path}"
    result = subprocess.run([sys.argv[1], mode, url], timeout=timeout,
                            env=dict(os.environ, no_proxy="127.0.0.1"),
                            stderr=subprocess.PIPE, text=True)
    if result.returncode != expected:
        raise RuntimeError(f"{path}: {result.returncode}: {result.stderr}")
    return result.stderr


with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
    threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        check("retry", 0)
        assert len(requests["/retry"]) >= 2
        check("drop", 0)
        assert 1024 in requests["/drop"], requests
        check("missing", 1)
        assert len(requests["/missing"]) == 1
        check("busy", 1)
        assert 1 < len(requests["/busy"]) <= 3
        check("stall", 3, "cancel", timeout=6)
        assert "Network timeout" in check("stall", 1, timeout=25)
    finally:
        finished.set()
        server.shutdown()
