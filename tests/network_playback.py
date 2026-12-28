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
failed_segments = set()


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        start = int(self.headers.get("Range", "bytes=0-").split("=")[1].split("-")[0])
        history = requests[self.path]
        history.append(start)
        data = media
        if self.path.startswith("/dash/"):
            if self.path == "/dash/retry/index.mpd":
                failed_segments.clear()
            if (self.path in ("/dash/retry/0-2.m4s", "/dash/retry/1-2.m4s")
                    and self.path not in failed_segments):
                failed_segments.add(self.path)
                self.send_error(503)
                return
            if self.path == "/dash/missing/0-2.m4s":
                self.send_error(404)
                return
            if self.path == "/dash/blocked/init-0.mp4":
                finished.wait(35)
                return
            data = (fixtures / "dash" / Path(self.path).name).read_bytes()
        elif self.path == "/clean/index.m3u8":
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


def check_dash():
    baseline = check("dash/clean/index.mpd", 0, "dash", timeout=15)
    recovered = check("dash/retry/index.mpd", 0, "dash", timeout=20)
    assert recovered == baseline, (recovered, baseline)
    for segment in ("0-2.m4s", "1-2.m4s"):
        clean = requests[f"/dash/clean/{segment}"]
        retries = requests[f"/dash/retry/{segment}"]
        assert clean and len(retries) > len(clean), requests
    # A permanently missing fragment must not trap playback in a seek loop.
    check("dash/missing/index.mpd", 0, "dash", timeout=10)
    assert requests["/dash/missing/0-2.m4s"] and requests["/dash/missing/0-4.m4s"]
    check("dash/blocked/index.mpd", 3, "cancel", timeout=6)
    assert requests["/dash/blocked/init-0.mp4"]


def check_http_and_hls():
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


dash = sys.argv[2:] == ["dash"]
if dash:
    support = subprocess.run([sys.argv[1], "supports", "dash"])
    if support.returncode == 77:
        print("Linked FFmpeg lacks the DASH demuxer")
        sys.exit(77)
    support.check_returncode()

with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
    threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        if dash:
            check_dash()
        else:
            check_http_and_hls()
    finally:
        finished.set()
        server.shutdown()
