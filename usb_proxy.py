#!/usr/bin/env python3
"""
usb_proxy.py — Network-free Localhost Web Cockpit Bridge over USB (/dev/ttyUSB0)
Serves the exact NobyOS 3.4.0 Web UI at http://127.0.0.1:8080/ with zero Wi-Fi/AP needed.
"""
import hmac, json, os, re, secrets, select, sys, termios, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

PORT_DEV = os.environ.get("NOBY_PORT", "/dev/ttyUSB0")
BIND_PORT = int(os.environ.get("NOBY_HTTP_PORT", "8080"))
HERE = os.path.dirname(os.path.abspath(__file__))
CSRF_TOKEN = secrets.token_urlsafe(24)
ALLOWED_HOSTS = {"127.0.0.1", "localhost", f"127.0.0.1:{BIND_PORT}", f"localhost:{BIND_PORT}"}
ALLOWED_ORIGINS = {f"http://127.0.0.1:{BIND_PORT}", f"http://localhost:{BIND_PORT}"}

def load_index_html():
    path = os.path.join(HERE, "web_assets.h")
    with open(path, "r", encoding="utf-8") as f:
        txt = f.read()
    m = re.search(r'R"rawliteral\((.*?)\)rawliteral"', txt, re.S)
    if not m:
        return "<h1>NobyOS USB Bridge</h1>"
    html = m.group(1)
    meta = f'<meta name="noby-csrf" content="{CSRF_TOKEN}">'
    return html.replace("<head>", "<head>\n" + meta, 1)

INDEX_HTML = load_index_html().encode("utf-8")

def _write_all(fd, data, timeout=2.0):
    """Write all bytes to non-blocking fd, handling partial os.write and EAGAIN."""
    view = memoryview(data)
    sent = 0
    total = len(view)
    deadline = time.monotonic() + timeout
    while sent < total:
        rem = deadline - time.monotonic()
        if rem <= 0:
            raise TimeoutError("serial write timeout")
        try:
            n = os.write(fd, view[sent:])
            if n <= 0:
                raise OSError("serial write returned 0")
            sent += n
        except BlockingIOError:
            _, w, _ = select.select([], [fd], [], min(0.05, rem))
            if not w and time.monotonic() >= deadline:
                raise TimeoutError("serial write timeout")


class SerialBridge:
    def __init__(self, dev):
        self.dev = dev
        self.lock = threading.Lock()
        self.fd = None
        self.open()

    def open(self):
        fd = os.open(self.dev, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        attrs = termios.tcgetattr(fd)
        attrs[0] = 0
        attrs[1] = 0
        attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
        attrs[3] = 0
        attrs[4] = attrs[5] = termios.B115200
        termios.tcsetattr(fd, termios.TCSANOW, attrs)
        self.fd = fd
        # Bounded drain of stale bytes (never hangs even on boot noise)
        dl = time.time() + 0.15
        while time.time() < dl:
            r, _, _ = select.select([fd], [], [], 0.03)
            if not r:
                break
            try:
                if not os.read(fd, 4096):
                    break
            except BlockingIOError:
                break

    def send_fast(self, line):
        """Low-latency serial write for joystick control (handles partial writes)."""
        with self.lock:
            try:
                if self.fd is None:
                    self.open()
                _write_all(self.fd, (line + "\n").encode("utf-8"), timeout=0.05)
                return True
            except OSError:
                return False

    def query(self, line, timeout=2.5):
        with self.lock:
            try:
                if self.fd is None:
                    self.open()
                # Bounded drain of unsolicited log lines
                dl0 = time.time() + 0.08
                while time.time() < dl0:
                    r, _, _ = select.select([self.fd], [], [], 0.0)
                    if not r:
                        break
                    try:
                        if not os.read(self.fd, 4096):
                            break
                    except BlockingIOError:
                        break
                _write_all(self.fd, (line + "\n").encode("utf-8"), timeout=min(2.0, timeout))
                buf = b""
                deadline = time.time() + timeout
                while time.time() < deadline:
                    r, _, _ = select.select([self.fd], [], [], 0.1)
                    if r:
                        try:
                            chunk = os.read(self.fd, 4096)
                            if chunk:
                                buf += chunk
                                text = buf.decode("utf-8", "ignore")
                                for ln in text.split("\n")[:-1]:
                                    ln = ln.strip("\r")
                                    if ln.startswith("@@JSON@@"):
                                        return ln[8:].strip()
                        except BlockingIOError:
                            pass
                return None
            except OSError:
                try:
                    if self.fd is not None:
                        os.close(self.fd)
                except Exception:
                    pass
                self.fd = None
                return None

BRIDGE = SerialBridge(PORT_DEV)

class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        pass

    def _send_json(self, code, body):
        data = body.encode("utf-8") if isinstance(body, str) else body
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def _read_body(self):
        n = int(self.headers.get("Content-Length", "0") or "0")
        return self.rfile.read(n).decode("utf-8", "ignore") if n > 0 else ""

    def _check_host(self):
        host = (self.headers.get("Host") or "").strip().lower()
        if host not in ALLOWED_HOSTS:
            self._send_json(403, '{"error":"forbidden host"}')
            return False
        return True

    def _check_origin_csrf(self):
        if not self._check_host():
            return False
        origin = (self.headers.get("Origin") or "").strip().lower()
        if origin and origin not in ALLOWED_ORIGINS:
            self._send_json(403, '{"error":"forbidden origin"}')
            return False
        tok = (self.headers.get("X-Noby-Csrf") or "").strip()
        if not hmac.compare_digest(tok, CSRF_TOKEN):
            self._send_json(403, '{"error":"missing or invalid csrf token"}')
            return False
        return True

    def do_GET(self):
        if not self._check_host():
            return
        p = self.path.split("?", 1)[0]
        if p == "/":
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Length", str(len(INDEX_HTML)))
            self.end_headers()
            self.wfile.write(INDEX_HTML)
            return
        if p == "/api/backup":
            if not self._check_origin_csrf():
                return
            cfg = BRIDGE.query("get_cfg", timeout=2.0) or "{}"
            alm = BRIDGE.query("get_alarms", timeout=2.0) or "[]"
            wif = BRIDGE.query("get_wifi", timeout=2.0) or "[]"
            blob = f'{{"config":{cfg},"alarms":{alm},"wifi":{wif}}}'
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Disposition", "attachment; filename=noby-backup.json")
            self.send_header("Content-Length", str(len(blob.encode("utf-8"))))
            self.end_headers()
            self.wfile.write(blob.encode("utf-8"))
            return
        cmd_map = {
            "/api/status":    ("status", 1.5),
            "/api/config":    ("get_cfg", 2.0),
            "/api/wifi":      ("get_wifi", 2.0),
            "/api/history":   ("get_history", 2.0),
            "/api/alarms":    ("get_alarms", 2.0),
            "/api/laps":      ("get_laps", 2.0),
            "/api/wifi/scan": ("scan", 6.0),
        }
        if p in cmd_map:
            cmd, to = cmd_map[p]
            res = BRIDGE.query(cmd, timeout=to)
            if res is None:
                self._send_json(503, '{"error":"serial timeout"}')
            else:
                self._send_json(200, res)
            return
        self._send_json(404, '{"error":"not found"}')

    def do_POST(self):
        if not self._check_origin_csrf():
            return
        p = self.path.split("?", 1)[0]
        body = self._read_body().replace("\r", " ").replace("\n", " ").strip()
        if p == "/api/cmd":
            try:
                obj = json.loads(body)
                if obj.get("c") == "drive":
                    BRIDGE.send_fast(f"d {int(obj.get('x',0))} {int(obj.get('y',0))}")
                    self._send_json(200, '{"ok":true}')
                    return
                if obj.get("c") == "stop":
                    BRIDGE.send_fast("d 0 0")
                    self._send_json(200, '{"ok":true}')
                    return
            except Exception:
                pass
            res = BRIDGE.query("cmd " + body, timeout=1.5)
        elif p == "/api/config":
            res = BRIDGE.query("set_cfg " + body, timeout=2.5)
        elif p == "/api/wifi":
            res = BRIDGE.query("set_wifi " + body, timeout=2.5)
        elif p == "/api/alarms":
            res = BRIDGE.query("set_alarms " + body, timeout=2.5)
        elif p == "/api/restore":
            try:
                obj = json.loads(body)
            except Exception:
                self._send_json(400, '{"error":"invalid json"}')
                return
            if not isinstance(obj, dict):
                self._send_json(400, '{"error":"invalid json"}')
                return
            results = []
            handled = False
            if 'config' in obj:
                handled = True
                results.append(BRIDGE.query('set_cfg ' + json.dumps(obj['config'], separators=(',',':')), timeout=2.5))
            if 'alarms' in obj:
                handled = True
                results.append(BRIDGE.query('set_alarms ' + json.dumps(obj['alarms'], separators=(',',':')), timeout=2.5))
            if 'wifi' in obj:
                handled = True
                # Firmware preserves existing passwords server-side when '****'.
                results.append(BRIDGE.query('set_wifi ' + json.dumps(obj['wifi'], separators=(',',':')), timeout=2.5))
            if not handled:
                # Flat legacy config JSON.
                results.append(BRIDGE.query('set_cfg ' + json.dumps(obj, separators=(',',':')), timeout=2.5))
            if any(r is None for r in results):
                self._send_json(503, json.dumps({"error":"serial timeout","note":"Wi-Fi passwords are not stored in backups"}))
            else:
                self._send_json(200, json.dumps({"ok":True,"note":"Wi-Fi passwords are not stored in backups"}))
            return
        elif p == "/api/ota":
            # Support local USB .bin upload directly from browser without Wi-Fi!
            self._handle_usb_ota()
            return
        else:
            self._send_json(200, '{"ok":true}')
            return
        self._send_json(200 if res else 503, res or '{"error":"serial timeout"}')

    def _handle_usb_ota(self):
        import subprocess, tempfile, glob, shutil
        n = int(self.headers.get("Content-Length", "0") or "0")
        raw = self.rfile.read(n) if n > 0 else b""
        ctype = self.headers.get("Content-Type", "")
        # Extract binary from multipart/form-data if present
        data = raw
        if "boundary=" in ctype:
            b = ("--" + ctype.split("boundary=", 1)[1].strip()).encode("latin1")
            parts = raw.split(b)
            for part in parts:
                if b"filename=" in part and b"\r\n\r\n" in part:
                    data = part.split(b"\r\n\r\n", 1)[1]
                    if data.endswith(b'\r\n'):
                        data = data[:-2]
                    break
        if len(data) < 4096 or data[0] != 0xE9:
            self._send_json(400, '{"error":"invalid .bin: ESP32 app image must be >= 4096 bytes and start with 0xE9"}')
            return
        tf = tempfile.NamedTemporaryFile(suffix=".bin", delete=False)
        tf.write(data); tf.close()
        esptool = shutil.which('esptool') or shutil.which('esptool.py')
        if not esptool:
            tools = glob.glob(os.path.expanduser('~/.arduino15/packages/esp32/tools/esptool_py/*/esptool'))
            if tools:
                esptool = tools[0]
        if not esptool:
            os.unlink(tf.name)
            self._send_json(500, "esptool not found")
            return
        with BRIDGE.lock:
            if BRIDGE.fd is not None:
                os.close(BRIDGE.fd); BRIDGE.fd = None
            r = subprocess.run([esptool, "--port", PORT_DEV, "--baud", "921600", "write-flash", "0x10000", tf.name], capture_output=True, text=True)
            os.unlink(tf.name)
            time.sleep(0.5)
            try: BRIDGE.open()
            except Exception: pass
        msg = "USB OTA OK! Rebooting..." if r.returncode == 0 else ("USB OTA Failed: " + r.stderr[-120:])
        self.send_response(200 if r.returncode == 0 else 500)
        self.send_header("Content-Type", "text/plain")
        self.end_headers()
        self.wfile.write(msg.encode("utf-8"))

if __name__ == "__main__":
    # Push exact laptop UTC epoch on startup so offline clock is immediately accurate
    time.sleep(0.3)
    BRIDGE.query(f"set_time {int(time.time())}", timeout=1.5)
    print(f"[USB-PROXY] NobyOS 3.4.0 Cockpit live at http://127.0.0.1:{BIND_PORT}/ (via {PORT_DEV})", flush=True)
    srv = ThreadingHTTPServer(("127.0.0.1", BIND_PORT), Handler)
    srv.serve_forever()
