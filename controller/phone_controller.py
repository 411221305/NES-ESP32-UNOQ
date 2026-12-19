#!/usr/bin/env python3

from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse, parse_qs
import socket
import threading
import msgpack

SOCKET_PATH = "/var/run/arduino-router.sock"
HOST = "0.0.0.0"
PORT = 8080

# RouterBridge uses one serial transport internally.  Serialize calls so two
# nearly simultaneous touch events cannot interleave on that transport.
bridge_lock = threading.Lock()


def send_button(button, pressed):
    request = [2, "set_button", [int(button), int(pressed)]]
    payload = msgpack.packb(request, use_bin_type=True)

    with bridge_lock:
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as client:
            client.settimeout(0.25)
            client.connect(SOCKET_PATH)
            client.sendall(payload)


PAGE = r"""<!doctype html>
<html lang="zh-Hant">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, user-scalable=no">
<title>NES Controller</title>
<style>
* { box-sizing: border-box; user-select: none; -webkit-user-select: none; }
html, body { width: 100%; height: 100%; }
body {
  margin: 0;
  overflow: hidden;
  background: #111;
  color: #eee;
  font-family: sans-serif;
  touch-action: none;
}
main {
  width: 100vw;
  height: 100dvh;
  min-height: 100vh;
  padding: 10px 16px;
  display: flex;
  flex-direction: column;
  justify-content: center;
}
h2 { text-align: center; margin: 0 0 10px; font-size: clamp(16px, 3vw, 24px); }
.rotate-note { display: none; }
.controller {
  width: 100%;
  display: grid;
  grid-template-columns: minmax(150px, 1fr) minmax(150px, .8fr) minmax(190px, 1fr);
  align-items: center;
  gap: clamp(12px, 3vw, 32px);
  margin: 0 auto;
}
.pad {
  width: min(30vw, 230px);
  justify-self: center;
  display: grid;
  grid-template-columns: repeat(3, 1fr);
  gap: clamp(5px, 1vw, 9px);
}
.middle { display: flex; flex-direction: column; align-items: center; gap: 18px; }
.small { display: flex; justify-content: center; gap: clamp(6px, 1.5vw, 12px); }
.actions { display: flex; justify-content: center; gap: clamp(8px, 2vw, 16px); }
button {
  min-width: 0;
  border: 0;
  border-radius: 14px;
  min-height: 52px;
  font-size: clamp(18px, 3vw, 24px);
  font-weight: bold;
  background: #333;
  color: white;
  touch-action: none;
  box-shadow: 0 3px 0 #000;
}
button.held { background: #0a84ff; transform: translateY(2px); }
.blank { visibility: hidden; }
.pad button { width: 100%; aspect-ratio: 1; min-height: 0; padding: 0; }
.a, .b {
  width: clamp(64px, 13vw, 100px);
  height: clamp(64px, 13vw, 100px);
  border-radius: 50%;
  min-height: 0;
  font-size: clamp(22px, 4vw, 30px);
}
.a { background: #c62828; }
.b { background: #1565c0; }
.small button {
  min-height: clamp(38px, 8vh, 52px);
  padding: 0 clamp(8px, 2vw, 20px);
  font-size: clamp(12px, 2vw, 16px);
}
@media (max-width: 600px) and (orientation: landscape) {
  main { padding-left: 10px; padding-right: 10px; }
  .controller { grid-template-columns: minmax(120px, 1fr) minmax(120px, .8fr) minmax(140px, 1fr); gap: 8px; }
  .pad { width: min(30vw, 180px); }
  .a, .b { width: clamp(54px, 12vw, 82px); height: clamp(54px, 12vw, 82px); }
}
@media (orientation: portrait) {
  main { justify-content: flex-start; padding-top: 18px; }
  .rotate-note {
    display: flex;
    align-items: center;
    justify-content: center;
    min-height: 52px;
    margin: 8px 0 18px;
    padding: 0 16px;
    border: 1px solid #555;
    border-radius: 12px;
    color: #ddd;
    font-size: 16px;
  }
  .controller { opacity: .28; pointer-events: none; }
}
</style>
</head>
<body>
<main>
  <h2>NES Controller</h2>
  <div class="rotate-note">請將手機旋轉至橫向使用</div>
  <div class="controller">
    <div class="pad">
      <button class="blank"></button><button data-id="0">▲</button><button class="blank"></button>
      <button data-id="2">◀</button><button class="blank"></button><button data-id="3">▶</button>
      <button class="blank"></button><button data-id="1">▼</button><button class="blank"></button>
    </div>
    <div class="middle">
      <div class="small">
        <button data-id="7">SELECT</button>
        <button data-id="6">START</button>
      </div>
    </div>
    <div class="actions">
      <button class="b" data-id="5">B</button>
      <button class="a" data-id="4">A</button>
    </div>
  </div>
</main>
<script>
const held = new Set();

function sendButton(id, pressed) {
  // HTTP/1.1 keep-alive on the server avoids a new TCP handshake per event.
  fetch("/button?id=" + id + "&pressed=" + (pressed ? 1 : 0), {
    method: "GET",
    cache: "no-store",
    keepalive: true
  }).catch(() => {});
}

function press(button, event) {
  event.preventDefault();
  const id = Number(button.dataset.id);
  if (!held.has(id)) {
    held.add(id);
    button.classList.add("held");
    sendButton(id, true);
  }
  if (event.pointerId !== undefined) button.setPointerCapture(event.pointerId);
}

function release(button, event) {
  event.preventDefault();
  const id = Number(button.dataset.id);
  if (held.has(id)) {
    held.delete(id);
    button.classList.remove("held");
    sendButton(id, false);
  }
}

document.querySelectorAll("button[data-id]").forEach(button => {
  button.addEventListener("pointerdown", event => press(button, event));
  button.addEventListener("pointerup", event => release(button, event));
  button.addEventListener("pointercancel", event => release(button, event));
  button.addEventListener("lostpointercapture", event => release(button, event));
});

window.addEventListener("blur", () => {
  held.forEach(id => sendButton(id, false));
  held.clear();
  document.querySelectorAll("button[data-id]").forEach(button => {
    button.classList.remove("held");
  });
});
</script>
</body>
</html>
"""


class ControllerHandler(BaseHTTPRequestHandler):
    # HTTP/1.1 lets the phone reuse its connection for successive button events.
    protocol_version = "HTTP/1.1"

    def setup(self):
        super().setup()
        self.connection.settimeout(2.0)
        self.connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)

    def _send_headers(self, status, content_type=None, length=0):
        self.send_response(status)
        if content_type:
            self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(length))
        self.send_header("Cache-Control", "no-store")
        self.send_header("Connection", "keep-alive")
        self.end_headers()

    def do_GET(self):
        parsed = urlparse(self.path)

        if parsed.path == "/":
            data = PAGE.encode("utf-8")
            self._send_headers(200, "text/html; charset=utf-8", len(data))
            self.wfile.write(data)
            return

        if parsed.path == "/button":
            query = parse_qs(parsed.query)
            try:
                button = int(query["id"][0])
                pressed = int(query["pressed"][0])
                if button < 0 or button > 7 or pressed not in (0, 1):
                    raise ValueError
            except (KeyError, ValueError, IndexError):
                data = b"invalid button"
                self._send_headers(400, "text/plain; charset=utf-8", len(data))
                self.wfile.write(data)
                return

            try:
                send_button(button, pressed)
            except OSError as error:
                print(f"RouterBridge error: {error}", flush=True)
                data = b"controller bridge unavailable"
                self._send_headers(503, "text/plain; charset=utf-8", len(data))
                self.wfile.write(data)
                return

            self._send_headers(204, length=0)
            return

        if parsed.path == "/health":
            data = b"NES controller online"
            self._send_headers(200, "text/plain; charset=utf-8", len(data))
            self.wfile.write(data)
            return

        data = b"not found"
        self._send_headers(404, "text/plain; charset=utf-8", len(data))
        self.wfile.write(data)

    def log_message(self, format, *args):
        pass


class ControllerServer(ThreadingHTTPServer):
    allow_reuse_address = True
    daemon_threads = True


server = ControllerServer((HOST, PORT), ControllerHandler)
print(f"NES controller running at http://0.0.0.0:{PORT}", flush=True)
try:
    server.serve_forever()
except KeyboardInterrupt:
    print("\nNES controller stopped.", flush=True)
finally:
    server.server_close()
