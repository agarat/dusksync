"""HTTP. Everything the consoles use starts with /sync/; the rest is the web page."""
import base64
import binascii
import logging
import sys
import threading
import urllib.parse
import zlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

from . import card, save, web
from .config import Keys
from .store import Store

MAX_BODY = 8 * 1024 * 1024 + 1  # the largest card a Wii can handle here, 1019 blocks
MAX_CONNECTIONS = 32
MESSAGES = {"unauthorized": 401, "bad_request": 400, "forbidden": 403, "not_found": 404, "too_large": 413}


class Server(ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self, config, address):
        self.config, self.keys, self.store = config, Keys(config.data), Store(config)
        self.slots = threading.BoundedSemaphore(MAX_CONNECTIONS)
        super().__init__(address, Handler)

    def process_request(self, request, client_address):
        if not self.slots.acquire(blocking=False):
            return self.shutdown_request(request)
        try:
            super().process_request(request, client_address)
        except BaseException:
            self.slots.release()
            raise

    def process_request_thread(self, request, client_address):
        try:
            super().process_request_thread(request, client_address)
        finally:
            self.slots.release()

    def handle_error(self, request, client_address):
        if isinstance(sys.exception(), ConnectionError):
            return logging.info("the connection was cut before the answer")
        logging.exception("request failed")


class Handler(BaseHTTPRequestHandler):
    timeout = 30
    server_version, sys_version = "Dusksync", ""

    def log_message(self, form, *args):
        logging.info(form, *args)

    def reply(self, status, body=b"", kind="application/octet-stream", **headers):
        self.send_response(status)
        for name, value in headers.items():
            self.send_header(name.replace("_", "-"), value)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.end_headers()
        self.wfile.write(body)

    def fail(self, code, status=None, **headers):
        self.close_connection = True
        self.reply(status or MESSAGES[code], f"{code}\n".encode(), "text/plain", X_Dusksync_Error=code, **headers)

    def body(self):
        length = self.headers.get("Content-Length", "")
        if not (length.isascii() and length.isdecimal()):
            return self.fail("bad_request")
        if int(length) > MAX_BODY:
            return self.fail("too_large")
        content = self.rfile.read(int(length))
        return content if len(content) == int(length) else self.fail("bad_request")

    def unpack(self, packed):
        """A card travels compressed: 2 MB take minutes over the Wii's Wi-Fi, and nearly all of it is empty."""
        unpacker = zlib.decompressobj()
        try:
            content = unpacker.decompress(packed, MAX_BODY)
        except zlib.error:
            return self.fail("bad_request")
        if len(content) == MAX_BODY:
            return self.fail("too_large")
        return content if unpacker.eof and not unpacker.unused_data else self.fail("bad_request")

    def is_admin(self):
        scheme, _, value = self.headers.get("Authorization", "").partition(" ")
        try:
            key = base64.b64decode(value).partition(b":")[2] if scheme == "Basic" else b""
        except (binascii.Error, ValueError):
            key = b""
        if self.server.keys.is_admin(key):
            return True
        self.fail("unauthorized", WWW_Authenticate='Basic realm="Dusksync"')
        return False

    def do_GET(self):
        if self.path == "/sync/health":
            return self.reply(200, b"ok\n", "text/plain")
        if self.path != "/" and not self.path.startswith("/save/"):
            return self.fail("not_found")
        if not self.is_admin():
            return None
        store = self.server.store
        if self.path == "/":
            content = web.page(self.server.config, store.versions(), self.server.keys.names(), store.seen())
            return self.reply(200, content.encode(), "text/html; charset=utf-8", Referrer_Policy="same-origin",
                              Content_Security_Policy="default-src 'none'; style-src 'unsafe-inline'; img-src data:; "
                                                      "form-action 'self'; base-uri 'none'; frame-ancestors 'none'")
        gci = store.get(self.path[6:].removesuffix(".gci"))
        if gci is None:
            return self.fail("not_found")
        name = f"01-{gci[:4].decode('ascii')}-gczelda2.gci"
        return self.reply(200, gci, Content_Disposition=f'attachment; filename="{name}"')

    def do_POST(self):
        if self.path in ("/sync/v1/save", "/sync/v1/card"):
            return self.sync(is_card=self.path.endswith("card"))
        return self.choose() if self.path == "/choose" else self.fail("not_found")

    def sync(self, is_card):
        scheme, _, key = self.headers.get("Authorization", "").partition(" ")
        console = self.server.keys.console(key.encode("latin-1", "replace")) if scheme == "Bearer" else None
        if not console:
            return self.fail("unauthorized")
        content = self.body()
        if content and is_card:
            content = self.unpack(content)
        if content is None:
            return None
        (name, kind), config = console, self.server.config
        zone = config.timezone if kind == "switch" else None  # Dusklight keeps UTC
        try:
            if is_card:
                if not content:
                    raise save.SaveError("no_card")
                gci = card.extract(content, save.GAMES[config.region])
            else:
                gci = content or None
            if gci is not None:
                save.check(gci, config.region)
                if not is_card:
                    gci = save.from_port(gci, zone)
            action, version, download = self.server.store.sync(name, gci, self.headers.get("X-Dusksync-Base", ""))
            if download is not None:
                if is_card:
                    download = zlib.compress(card.insert(content, download))
                elif zone:
                    download = save.to_utc_port(download, zone)
        except save.SaveError as error:
            logging.info("%s: %s", name, error.code)
            return self.fail(error.code, 422)
        logging.info("%s: %s %s", name, action, version[:8])
        extra = {}
        if action != "conflict" and (source := self.server.store.source(version)):
            extra["X_Dusksync_Summary"] = save.summary(*source).encode().decode("latin-1")  # travels in UTF-8
        return self.reply(409 if action == "conflict" else 200, download or b"",
                          X_Dusksync_Action=action, X_Dusksync_Version=version, **extra)

    def choose(self):
        if not self.is_admin():
            return None
        if self.headers.get("Sec-Fetch-Site") != "same-origin":  # browsers resend the key on their own
            return self.fail("forbidden")
        content = self.body()
        if content is None:
            return None
        form = urllib.parse.parse_qs(content.decode("latin-1"))
        version, shown = (form.get(name, [""])[0] for name in ("version", "shown"))
        if not (shown.isascii() and shown.isdecimal()) or len(shown) > 15:
            return self.fail("bad_request")
        if not self.server.store.choose(version, int(shown)):
            return self.fail("not_found")
        return self.reply(303, Location="/")


def make_server(config, address=None):
    return Server(config, address or ("0.0.0.0", config.port))
