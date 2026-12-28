"""Exercise the native reader against a loopback HTTP server."""

from collections import defaultdict
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import subprocess
import sys
import threading


fixtures = Path(__file__).with_name("fixtures")
media = (fixtures / "av.mp4").read_bytes()
initial = b"""#EXTM3U
#EXT-X-VERSION:3
#EXT-X-TARGETDURATION:1
#EXT-X-MEDIA-SEQUENCE:0
#EXTINF:1,
0.ts
#EXTINF:1,
1.ts
"""
complete = initial + b"""#EXTINF:1,
2.ts
#EXTINF:1,
3.ts
#EXT-X-ENDLIST
"""
requests = defaultdict(list)
finished = threading.Event()


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        start = int(self.headers.get("Range", "bytes=0-").split("=")[1].split("-")[0])
        history = requests[self.path]
        history.append(start)
        data = media
        if self.path == "/clean/index.m3u8":
            data = complete
        elif self.path == "/live/index.m3u8":
            # Publish the last two seconds after a failed playlist refresh.
            if len(history) == 2:
                self.send_error(503)
                return
            data = initial if len(history) == 1 else complete
        elif self.path == "/blocked/index.m3u8":
            data = complete
        elif self.path == "/live/2.ts" and len(history) % 2:
            # Fail the first fetch on each inspection or decode pass.
            self.send_error(503)
            return
        elif self.path in ("/stall", "/blocked/0.ts"):
            finished.wait(35)
            return
        elif self.path.endswith(".ts"):
            data = (fixtures / "hls" / Path(self.path).name).read_bytes()
        if self.path == "/missing":
            self.send_error(404)
            return
        if self.path == "/busy" or (self.path == "/retry" and len(history) == 1):
            self.send_error(503)
            return
        self.send_response(206 if "Range" in self.headers else 200)
        self.send_header("Accept-Ranges", "bytes")
        self.send_header("Content-Length", str(len(data) - start))
        if "Range" in self.headers:
            self.send_header("Content-Range", f"bytes {start}-{len(data)-1}/{len(data)}")
        self.end_headers()
        end = 1024 if self.path == "/drop" and len(history) == 1 else len(data)
        self.wfile.write(data[start:end])


def check(path, expected, mode="inspect", timeout=10):
    url = f"http://127.0.0.1:{server.server_port}/{path}"
    result = subprocess.run([sys.argv[1], mode, url], timeout=timeout,
                            env=dict(os.environ, no_proxy="127.0.0.1"),
                            capture_output=True, text=True)
    if result.returncode != expected:
        raise RuntimeError(f"{path}: {result.returncode}: {result.stderr}")
    return result.stderr if expected else result.stdout


with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
    threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        baseline = check("clean/index.m3u8", 0, "hls")
        recovered = check("live/index.m3u8", 0, "hls", timeout=20)
        assert recovered == baseline, (recovered, baseline)
        assert len(requests["/live/index.m3u8"]) > len(requests["/clean/index.m3u8"])
        assert len(requests["/live/2.ts"]) >= 4, requests
        check("blocked/index.m3u8", 3, "cancel", timeout=6)
        assert requests["/blocked/0.ts"]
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
