import base64
import contextlib
import hashlib
import http.client
import io
import json
import re
import socket
import sqlite3
import tempfile
import threading
import unittest
import zlib
from datetime import date, timedelta
from pathlib import Path

from dusksync import __main__ as cli
from dusksync import app, card, config, store
from samples import EMPTY, as_port, card_without_save, entry, gci, ticks, zelda_card
from samples import save as save_data

CONSOLES = {"den": "wii", "handheld": "switch", "pocket": "3ds"}


def raw(content):
    return card.insert(zelda_card(bytes(0x8000)), content)


def sha(text):
    return hashlib.sha256(text.encode()).hexdigest()


class ServerTest(unittest.TestCase):
    settings = ""

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name)
        (self.folder / "config.toml").write_text('region = "USA"\ntimezone = "UTC"\nlanguage = "en"\n' + self.settings)
        keys = {"admin": sha("key-admin"),
                "consoles": {name: {"type": kind, "key": sha(f"key-{name}")} for name, kind in CONSOLES.items()}}
        (self.folder / "data").mkdir()
        (self.folder / "data/keys.json").write_text(json.dumps(keys))
        self.start()

    def start(self):
        self.server = app.make_server(config.load(self.folder / "config.toml"), ("127.0.0.1", 0))
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)

    def request(self, method, path, body=None, headers=()):
        connection = http.client.HTTPConnection(*self.server.server_address, timeout=5)
        self.addCleanup(connection.close)
        connection.request(method, path, body, dict(headers))
        response = connection.getresponse()
        return response, response.read()

    def sync(self, console, content=b"", base="", form="save", key=None):
        if form == "card" and content:
            content = zlib.compress(content)
        response, body = self.request("POST", f"/sync/v1/{form}", content, {
            "Authorization": f"Bearer {key or 'key-' + console}", "X-Dusksync-Base": base})
        if form == "card" and response.status == 200 and body:
            body = zlib.decompress(body)
        self.error = response.headers.get("X-Dusksync-Error")
        self.summary = response.headers.get("X-Dusksync-Summary")
        return response.status, response.headers.get("X-Dusksync-Action"), response.headers.get("X-Dusksync-Version"), body

    def admin(self, method="GET", path="/", body=None, headers=()):
        token = base64.b64encode(b"admin:key-admin").decode()
        return self.request(method, path, body, {"Authorization": f"Basic {token}", **dict(headers)})

    def shown(self):
        return re.search(r'name="shown" value="(\d+)"', self.admin()[1].decode())[1]

    def choose(self, version, shown=None):
        response, _ = self.admin("POST", "/choose", f"version={version}&shown={shown or self.shown()}",
                                 {"Sec-Fetch-Site": "same-origin"})
        self.assertEqual(response.status, 303)


class SyncTest(ServerTest):
    def test_neither_side_changed(self):
        _, _, version, _ = self.sync("handheld", gci(1))
        self.assertEqual(self.sync("handheld", gci(1), version), (200, "same", version, b""))

    def test_only_local_changed(self):
        _, action, first, _ = self.sync("handheld", gci(1))
        self.assertEqual(action, "uploaded")
        status, action, second, _ = self.sync("handheld", gci(2), first)
        self.assertEqual((status, action), (200, "uploaded"))
        self.assertEqual(self.sync("pocket"), (200, "download", second, gci(2)))

    def test_only_server_changed(self):
        _, _, first, _ = self.sync("handheld", gci(1))
        self.sync("pocket", gci(1), first)
        _, _, second, _ = self.sync("handheld", gci(2), first)
        self.assertEqual(self.sync("pocket", gci(1), first), (200, "download", second, gci(2)))

    def test_both_changed_to_different_saves(self):
        _, _, first, _ = self.sync("handheld", gci(1))
        _, _, second, _ = self.sync("handheld", gci(2), first)
        self.assertEqual(self.sync("pocket", gci(3), first), (409, "conflict", second, b""))
        self.assertEqual(self.sync("pocket", gci(3), first)[1], "conflict")
        self.assertEqual(self.sync("handheld", gci(2), second)[1], "same")

    def test_both_changed_to_the_same_save(self):
        _, _, first, _ = self.sync("handheld", gci(1))
        _, _, second, _ = self.sync("handheld", gci(2), first)
        self.assertEqual(self.sync("pocket", gci(2, mtime=999), first), (200, "same", second, b""))

    def test_first_sync_with_a_different_save_is_a_conflict(self):
        self.sync("handheld", gci(1))
        self.assertEqual(self.sync("pocket", gci(2))[1], "conflict")

    def test_nothing_anywhere(self):
        self.assertEqual(self.sync("handheld"), (200, "same", "", b""))
        self.assertEqual(self.sync("den", card_without_save(), form="card"), (200, "same", "", b""))

    def test_saves_survive_a_restart(self):
        _, _, version, _ = self.sync("handheld", gci(1))
        self.start()
        self.assertEqual(self.sync("pocket"), (200, "download", version, gci(1)))

    def test_card_is_converted_both_ways(self):
        _, _, first, _ = self.sync("den", raw(gci(1)), form="card")
        self.assertEqual(self.sync("handheld")[3], gci(1))
        _, _, second, _ = self.sync("handheld", gci(2), first)
        self.assertEqual(self.sync("den", raw(gci(1)), first, "card"),
                         (200, "download", second, card.insert(raw(gci(1)), gci(2))))

    def test_a_card_without_the_save_receives_it(self):
        self.sync("handheld", gci(1))
        _, action, version, content = self.sync("den", card_without_save(), form="card")
        self.assertEqual(action, "download")
        self.assertEqual(self.sync("den", content, version, "card")[1], "same")

    def test_a_card_that_does_not_unpack(self):
        headers = {"Authorization": "Bearer key-den", "X-Dusksync-Base": ""}
        packed = zlib.compress(raw(gci(1)))
        for content, status in ((raw(gci(1)), 400), (packed[:-9], 400), (packed + b"x", 400), (zlib.compress(bytes(64 << 20)), 413)):
            with self.subTest(content[:8]):
                self.assertEqual(self.request("POST", "/sync/v1/card", content, headers)[0].status, status)

    def test_port_checksums_do_not_make_a_different_save(self):
        _, _, version, _ = self.sync("pocket", as_port(gci(1)))
        self.assertEqual(self.sync("pocket", as_port(gci(1)), version)[1], "same")
        self.assertEqual(self.sync("den", raw(gci(1)), version, "card")[1], "same")


class ClockTest(ServerTest):
    def setUp(self):
        super().setUp()
        (self.folder / "config.toml").write_text('region = "USA"\ntimezone = "America/Santiago"\nlanguage = "en"\n')
        self.start()

    def test_the_type_of_console_decides_its_clock(self):
        utc, local = gci(1, date=ticks(2026, 12, 27, 22, 57)), gci(1, date=ticks(2026, 12, 27, 19, 57))
        version = self.sync("handheld", utc)[2]
        self.assertEqual(self.sync("pocket"), (200, "download", version, local))
        self.assertEqual(self.sync("handheld"), (200, "download", version, utc))
        self.assertEqual(self.sync("pocket", local, version)[1], "same")


class ConflictTest(ServerTest):
    def setUp(self):
        super().setUp()
        _, _, self.first, _ = self.sync("handheld", gci(1))
        _, _, self.second, _ = self.sync("handheld", gci(2), self.first)
        self.sync("pocket", gci(3), self.first)
        page = self.admin()[1].decode()
        self.third = next(v for v in re.findall(r'name="version" value="([0-9a-f]{64})"', page)
                          if v not in (self.first, self.second))

    def test_choosing_the_server_copy_replaces_the_other_one(self):
        self.choose(self.second)
        self.assertEqual(self.sync("pocket", gci(3), self.first), (200, "download", self.second, gci(2)))

    def test_choosing_the_conflicting_copy_sends_it_to_the_rest(self):
        self.choose(self.third)
        self.assertEqual(self.sync("pocket", gci(3), self.first), (200, "same", self.third, b""))
        self.assertEqual(self.sync("handheld", gci(2), self.second), (200, "download", self.third, gci(3)))

    def test_an_old_version_can_be_restored_everywhere(self):
        self.choose(self.first)
        self.assertEqual(self.sync("handheld", gci(2), self.second), (200, "download", self.first, gci(1)))

    def test_a_conflict_that_arrived_later_still_waits(self):
        shown = self.shown()
        self.sync("den", raw(gci(4)), self.first, "card")
        self.choose(self.second, shown)
        self.assertEqual(self.sync("pocket", gci(3), self.first)[1], "download")
        self.assertEqual(self.sync("den", raw(gci(4)), self.first, "card")[1], "conflict")


class SafetyTest(ServerTest):
    def test_rejects_wrong_keys(self):
        for key in ("other", "key-admin", "ñ"):
            with self.subTest(key):
                self.assertEqual(self.sync("handheld", gci(1), key=key.encode().decode("latin-1"))[0], 401)
                self.assertEqual(self.error, "unauthorized")
        self.assertEqual(self.request("GET", "/")[0].status, 401)
        console = base64.b64encode(b"admin:key-handheld").decode()
        self.assertEqual(self.request("GET", "/", None, {"Authorization": f"Basic {console}"})[0].status, 401)

    def test_says_why_a_save_is_rejected(self):
        blank = entry(count=4) + save_data(EMPTY, EMPTY, EMPTY)
        for code, content in {"wrong_region": gci(1, game=b"GZ2P"), "not_a_save": b"x" * 100, "empty_save": blank}.items():
            with self.subTest(code):
                self.assertEqual((self.sync("handheld", content)[0], self.error), (422, code))
        self.assertEqual((self.sync("den", form="card")[0], self.error), (422, "no_card"))
        self.assertEqual((self.sync("den", b"x" * 0x20000, form="card")[0], self.error), (422, "card_damaged"))
        self.assertEqual(self.sync("handheld")[1], "same")

    def test_tells_what_the_current_save_has(self):
        self.sync("handheld")
        self.assertIsNone(self.summary)
        version = self.sync("handheld", gci(300))[2]
        self.assertEqual(self.summary, "0 300 handheld")
        self.sync("pocket")
        self.assertEqual(self.summary, "0 300 handheld")
        self.assertEqual(self.sync("den", raw(gci(300)), version, form="card")[1], "same")
        self.assertEqual(self.summary, "0 300 handheld")
        self.assertEqual(self.sync("pocket", gci(2))[1], "conflict")
        self.assertIsNone(self.summary)

    def test_names_of_any_language_fit_in_an_answer(self):
        keys = json.loads((self.folder / "data/keys.json").read_text())
        keys["consoles"]["Salón\r\nX: 日本"] = {"type": "3ds", "key": sha("key-odd")}
        (self.folder / "data/keys.json").write_text(json.dumps(keys))
        self.assertEqual(self.sync("odd", gci(5))[1], "uploaded")
        self.assertEqual(self.summary.encode("latin-1").decode(), "0 5 SalónX: 日本")

    def test_rejects_oversized_uploads_without_reading_them(self):
        response, _ = self.request("POST", "/sync/v1/save", None, {
            "Authorization": "Bearer key-handheld", "Content-Length": str(2**30)})
        self.assertEqual(response.status, 413)

    def test_rejects_choices_from_other_sites(self):
        _, _, first, _ = self.sync("handheld", gci(1))
        _, _, second, _ = self.sync("handheld", gci(2), first)
        for headers in ({}, {"Sec-Fetch-Site": "cross-site"}):
            with self.subTest(headers):
                self.assertEqual(self.admin("POST", "/choose", f"version={first}&shown=9", headers)[0].status, 403)
        self.assertEqual(self.sync("pocket")[2], second)

    def test_unusable_choices(self):
        for body in ("version=none&shown=1", "version=none&shown=x", ""):
            with self.subTest(body):
                self.assertIn(self.admin("POST", "/choose", body, {"Sec-Fetch-Site": "same-origin"})[0].status, (400, 404))

    def test_health_needs_no_key(self):
        response, body = self.request("GET", "/sync/health")
        self.assertEqual((response.status, body), (200, b"ok\n"))

    def test_too_many_connections_do_not_exhaust_the_server(self):
        idle = [socket.create_connection(self.server.server_address) for _ in range(app.MAX_CONNECTIONS + 5)]
        for connection in idle:
            connection.close()
        for _ in range(50):
            with contextlib.suppress(OSError, http.client.HTTPException):
                if self.request("GET", "/sync/health")[0].status == 200:
                    return
        self.fail("the server did not recover")

    def test_a_removed_console_is_refused_without_a_restart(self):
        self.assertEqual(self.sync("handheld")[0], 200)
        cli.main(["--config", str(self.folder / "config.toml"), "remove", "handheld"])
        self.assertEqual(self.sync("handheld")[0], 401)


class PageTest(ServerTest):
    def test_shows_what_is_needed_to_choose(self):
        self.sync("handheld", gci(123))
        page = self.admin()[1].decode()
        for text in ("Link", "123", "handheld", "2000-01-01 00:00", "0:00"):
            with self.subTest(text):
                self.assertIn(text, page)

    def test_downloads_a_version(self):
        version = self.sync("handheld", gci(1))[2]
        response, body = self.admin(path=f"/save/{version}.gci")
        self.assertEqual((response.status, body), (200, gci(1)))
        self.assertIn("attachment", response.headers["Content-Disposition"])
        self.assertEqual(self.request("GET", f"/save/{version}.gci")[0].status, 401)
        self.assertEqual(self.admin(path="/save/none.gci")[0].status, 404)

    def test_names_are_escaped(self):
        self.server.store.sync("<b>", gci(1), "")
        self.assertNotIn(b"<b>", self.admin()[1])


class HistoryTest(ServerTest):
    settings = "[history]\nkeep = 3\n[backup]\nkeep_days = 2\n"

    def test_old_versions_go_but_never_the_current_or_waiting_ones(self):
        _, _, first, _ = self.sync("handheld", gci(0))
        base = first
        self.sync("pocket", gci(100))  # waiting for a choice
        for number in range(1, 7):
            _, _, base, _ = self.sync("handheld", gci(number), base)
        self.assertEqual(self.sync("pocket", gci(100))[1], "conflict")
        self.choose(self.sync("pocket")[2])
        self.assertEqual(self.sync("pocket")[3], gci(6))
        self.assertEqual(self.sync("den", raw(gci(0)), first, "card")[1], "conflict")

    def test_restoring_an_old_version_keeps_it(self):
        _, _, first, _ = self.sync("handheld", gci(0))
        _, _, second, _ = self.sync("handheld", gci(1), first)
        self.choose(first)
        base = first
        for number in range(2, 5):
            _, _, base, _ = self.sync("pocket", gci(number), base)
            self.choose(first)
            base = first
        self.assertEqual(self.sync("handheld")[1:], ("download", first, gci(0)))
        self.assertEqual(self.sync("handheld", gci(1), second)[1], "conflict")  # forgotten, so it is never replaced

    def test_daily_backup_rotates(self):
        self.sync("handheld", gci(1))
        today = date(2026, 12, 27)
        for days in range(4):
            self.server.store.backup(today + timedelta(days))
            self.server.store.backup(today + timedelta(days))
        names = sorted(p.name for p in (self.folder / "data/backups").iterdir())
        self.assertEqual(names, ["dusksync-2026-12-29.db", "dusksync-2026-12-30.db"])
        with contextlib.closing(sqlite3.connect(self.folder / "data/backups" / names[0])) as copy:
            self.assertEqual(copy.execute("SELECT count(*) FROM versions").fetchone(), (1,))


class CommandTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name)

    def run_cli(self, *args):
        output = io.StringIO()
        with contextlib.redirect_stdout(output), contextlib.redirect_stderr(output):
            try:
                code = cli.main(["--config", str(self.folder / "config.toml"), *args])
            except SystemExit as stop:
                code = stop.code
        return code, output.getvalue()

    def test_from_nothing_to_a_ready_console(self):
        code, output = self.run_cli("init", "--timezone", "America/Santiago", "--language", "es")
        self.assertFalse(code, output)
        settings = config.load(self.folder / "config.toml")
        self.assertEqual((settings.region, settings.language, str(settings.timezone)), ("USA", "es", "America/Santiago"))
        for kind, path in {"wii": "apps/dusksync", "3ds": "3ds/dusksync",
                           "switch": "switch/dusklight/mod_data/io.github.agarat.dusksync"}.items():
            with self.subTest(kind):
                out = self.folder / f"sd-{kind}"
                code, output = self.run_cli("add", f"my {kind}", "--type", kind, "--server", "http://192.168.1.50:8090",
                                            "--out", str(out))
                self.assertFalse(code, output)
                text = (out / path / "config.ini").read_text()
                self.assertIn("server = http://192.168.1.50:8090\n", text)
                self.assertIn("region = USA\n", text)
                key = re.search(r"^key = (\S+)$", text, re.M)[1]
                self.assertGreaterEqual(len(key), 40)
                self.assertNotIn(key, (self.folder / "data/keys.json").read_text())
        self.assertEqual((self.folder / "data/keys.json").stat().st_mode & 0o777, 0o600)

    def test_init_and_add_never_overwrite(self):
        self.run_cli("init")
        before = (self.folder / "config.toml").read_text(), (self.folder / "data/keys.json").read_text()
        self.assertTrue(self.run_cli("init")[0])
        self.run_cli("add", "a", "--type", "wii", "--server", "https://x.example", "--out", str(self.folder / "sd"))
        self.assertTrue(self.run_cli("add", "a", "--type", "wii", "--server", "https://x.example", "--out", str(self.folder / "b"))[0])
        self.assertTrue(self.run_cli("add", "b", "--type", "wii", "--server", "https://x.example", "--out", str(self.folder / "sd"))[0])
        self.assertEqual((self.folder / "config.toml").read_text(), before[0])
        self.assertEqual(json.loads((self.folder / "data/keys.json").read_text())["admin"], json.loads(before[1])["admin"])

    def test_refuses_addresses_the_consoles_will_not_use(self):
        self.run_cli("init")
        for server in ("192.168.1.50:8090", "http://saves.example", "http://8.8.8.8", "http://server.local:8090", "https://", "ftp://x"):
            with self.subTest(server):
                self.assertTrue(self.run_cli("add", "a", "--type", "wii", "--server", server, "--out", str(self.folder / "sd"))[0])
        self.assertFalse((self.folder / "sd").exists())

    def test_explains_configuration_mistakes(self):
        for text, expected in {
            'port = "x"': "port", "port = 70000": "port", 'region = "JAP"': "region", 'timezone = "Mars/Base"': "timezone",
            'language = "fr"': "language", 'prot = 8090': "prot", "port = 1\nport 2": "line 2",
            "[history]\nkeep = 0": "history.keep", "[backup]\nkeep_day = 3": "backup.keep_day", "history = 3": "history",
        }.items():
            with self.subTest(text):
                (self.folder / "config.toml").write_text(text)
                with self.assertRaisesRegex(config.ConfigError, re.escape(expected)):
                    config.load(self.folder / "config.toml")
        code, output = self.run_cli("serve")
        self.assertTrue(code)
        self.assertNotIn("Traceback", output)

    def test_imports_the_earlier_database(self):
        self.run_cli("init", "--timezone", "America/Santiago")
        old = self.folder / "old"
        old.mkdir()
        first, second = gci(1), gci(2)
        with contextlib.closing(sqlite3.connect(old / "partidas.db")) as db, db:
            db.execute("CREATE TABLE versions (n INTEGER PRIMARY KEY, hash TEXT, gci BLOB, device TEXT, received TEXT, pending INTEGER)")
            db.execute("CREATE TABLE head (one INTEGER PRIMARY KEY, hash TEXT)")
            for content in (first, second):
                db.execute("INSERT INTO versions (hash, gci, device, received, pending) VALUES (?, ?, 'switch', '27/12/2026 19:54', 0)",
                           (hashlib.sha256(content[64:]).hexdigest(), content))
            db.execute("INSERT INTO head VALUES (1, ?)", (hashlib.sha256(first[64:]).hexdigest(),))
        code, output = self.run_cli("import", str(old))
        self.assertFalse(code, output)
        saves = store.Store(config.load(self.folder / "config.toml"))
        self.assertEqual(saves.sync("x", None, "")[2], first)
        self.assertEqual([v.received for v in saves.versions()], [1798412040, 1798412040])
        self.assertTrue(self.run_cli("import", str(old))[0])  # only into an empty database


if __name__ == "__main__":
    unittest.main()
