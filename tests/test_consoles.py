import socket
import ssl
import subprocess
import tempfile
import threading
import unittest
from pathlib import Path

from dusksync import card
from samples import card_without_save, gci
from test_server import ServerTest, raw

ROOT = Path(__file__).resolve().parent.parent
COMMON = ROOT / "consoles/common"
MBEDTLS = ROOT / "build/mbedtls"
SAME, UPLOADED, DOWNLOADED, CONFLICT, ERROR = range(5)
NAMES = {"wii": "den", "3ds": "pocket", "switch": "handheld"}


def build():
    """Compiles the shared code with sanitizers, and mbedTLS once."""
    objects = ROOT / "build/host"
    objects.mkdir(parents=True, exist_ok=True)
    if not MBEDTLS.exists():
        subprocess.run([COMMON / "get-mbedtls.sh", ROOT / "build"], check=True)
    pem = (COMMON / "ca.pem").read_bytes() + b"\0"
    (objects / "ca_pem.h").write_text(
        f"static const unsigned char ca_pem[] = {{{','.join(map(str, pem))}}};\n#define ca_pem_size sizeof(ca_pem)\n")
    flags = ["-I", MBEDTLS / "include", "-I", COMMON, "-I", objects, '-DMBEDTLS_USER_CONFIG_FILE="tls_config.h"']
    library = objects / "mbedtls.a"
    if not library.exists() or library.stat().st_mtime < (COMMON / "tls_config.h").stat().st_mtime:
        sources = sorted((MBEDTLS / "library").glob("*.c"))
        jobs = [subprocess.Popen(["gcc", "-O2", "-w", *flags, "-c", *sources[i::4]], cwd=objects) for i in range(4)]
        if any([job.wait() for job in jobs]):
            raise RuntimeError("mbedTLS does not compile")
        subprocess.run(["ar", "rcs", library, *objects.glob("*.o")], check=True)
    program = objects / "console"
    subprocess.run(["gcc", "-std=gnu11", "-Wall", "-Wextra", "-g", "-fsanitize=address,undefined", "-DHTTP_TLS", *flags,
                    ROOT / "tests/console.c", ROOT / "consoles/wii/source/nincfg.c", *(COMMON / f"{name}.c" for name in ("config", "text", "sync", "parse", "http", "card", "tls")),
                    library, "-lz", "-o", program], check=True)
    return program


def build_screens(console):
    """The screens of the 3DS or the Wii, with the pictures that the console carries."""
    folder = ROOT / "build/host" / console
    folder.mkdir(parents=True, exist_ok=True)
    with open(folder / "ui_data.h", "w") as file:
        for data in sorted((ROOT / "consoles" / console / "ui").iterdir()):
            file.write(f"static const unsigned char {data.name.replace('.', '_')}[] = {{{','.join(map(str, data.read_bytes()))}}};\n")
    program = folder / "ui"
    subprocess.run(["gcc", "-std=gnu11", "-Wall", "-Wextra", "-g", "-fsanitize=address,undefined", '-DVERSION="1.0.0"', *(["-DWII"] if console == "wii" else []),
                    "-I", COMMON, "-I", folder, ROOT / "tests/ui.c", ROOT / "consoles" / console / "source/layout.c",
                    *(COMMON / f"{name}.c" for name in ("ui", "screen", "text")), "-o", program], check=True)
    return program


class ScreenTest(unittest.TestCase):
    def test_every_message_fits(self):
        for console in ("3ds", "wii"):
            with self.subTest(console):
                result = subprocess.run([build_screens(console), "check"], capture_output=True, text=True, timeout=60)
                self.assertEqual((result.stdout, result.stderr, result.returncode), ("", "", 0))


class BackgroundTest(unittest.TestCase):
    def test_light_and_calls_of_the_game(self):
        with tempfile.TemporaryDirectory() as folder:
            program = Path(folder) / "background"
            subprocess.run(["gcc", "-std=gnu11", "-Wall", "-Wextra", "-Wno-int-to-pointer-cast", "-g", "-fsanitize=address,undefined", "-I", ROOT / "tests/3ds", "-I", COMMON,
                            ROOT / "tests/background.c", COMMON / "sync.c", COMMON / "parse.c", COMMON / "text.c", "-o", program], check=True)
            self.assertEqual(subprocess.run([program], cwd=folder, capture_output=True, text=True, check=True).stdout, "")


class CodeTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.program = build()

    def output(self, *args):
        result = subprocess.run([self.program, *args], capture_output=True, text=True, timeout=20)
        self.assertEqual((result.returncode, result.stderr), (0, ""))
        return result.stdout.strip()

    def test_background_timing(self):
        self.output("watch")

    def test_nintendont_settings(self):
        self.output("nincfg")

    def test_addresses(self):
        for text, expected in {
            "https://saves.example": "2 saves.example 443 00000000", "https://saves.example:8443/": "2 saves.example 8443 00000000",
            "http://192.168.1.50:8090": "1 192.168.1.50 8090 c0a80132", "http://10.0.0.2": "1 10.0.0.2 80 0a000002",
            "http://172.31.0.1": "1 172.31.0.1 80 ac1f0001", "https://203.0.113.9": "2 203.0.113.9 443 cb007109",
        }.items():
            with self.subTest(text):
                self.assertEqual(self.output("url", text), expected)
        for text in ("http://saves.example", "http://8.8.8.8", "http://172.32.0.1", "http://192.168.1.50.evil.example", "192.168.1.50",
                     "http://192.168.1", "https://", "https://a/b", "https://a:0", "https://a:x", "https://a\r\nb", "https://user@a"):
            with self.subTest(text):
                self.assertTrue(self.output("url", text).startswith("0 "))

    def test_configuration(self):
        good = "server = https://a.example\nkey = abc\n"
        for text, expected in {
            good: "0|https://a.example|abc||auto|USA|1",
            "\ufeff; note\r\n\r\nSERVER=https://a.example\r\n key =  abc \t\r\nlanguage = es ; note\r\nregion=EUR\r\nOpen_Game=no\r\n"
            "save = sd:/my saves/a;b.raw # note": "0|https://a.example|abc|sd:/my saves/a;b.raw|es|EUR|0",
            "server = https://a.example": "-1", "": "-1", good + "keey = 1": "3", good + "\nregion = JAP": "4",
            "server = http://8.8.8.8\nkey = a": "1", "server = https://a.example\nkey = " + "k" * 128: "2",
            "server = https://a.example\nkey = " + "k" * 900: "2", good + "language": "3", good + "open_game = maybe": "3", good + "key = a b": "3",
        }.items():
            with self.subTest(text[:60]), tempfile.NamedTemporaryFile("w", encoding="utf-8", newline="") as file:
                file.write(text)
                file.flush()
                output = self.output("config", file.name)
                self.assertEqual(output if expected[0] == "0" else output.split("|")[0], expected)


class ConsoleTest(ServerTest):
    @classmethod
    def setUpClass(cls):
        cls.program = build()

    def console(self, kind, content=None, server=None, key=None):
        folder = Path(tempfile.mkdtemp(dir=self.folder))
        server = server or f"http://127.0.0.1:{self.server.server_address[1]}"
        (folder / "config.ini").write_text(f"server = {server}\r\nkey = {key or 'key-' + NAMES[kind]}\r\n")
        form = "card" if kind == "wii" else "save"
        save = folder / f"game.{form}"
        if content is not None:
            save.write_bytes(content)

        def run(*mode):
            result = subprocess.run([self.program, "sync", folder / "config.ini", save, folder, form, *mode],
                                    capture_output=True, text=True, timeout=30)
            self.assertEqual(result.stderr, "")
            self.said = result.stdout.strip()
            return result.returncode
        return save, folder, run

    def test_saves_travel_between_consoles(self):
        wii, _, run_wii = self.console("wii", raw(gci(1)))
        ds, folder, run_ds = self.console("3ds")
        self.assertEqual([run_wii(), run_wii()], [UPLOADED, SAME])
        self.assertEqual([run_ds(), run_ds()], [DOWNLOADED, SAME])
        self.assertEqual(ds.read_bytes(), gci(1))
        ds.write_bytes(gci(2))
        self.assertEqual([run_ds(), run_wii(), run_wii()], [UPLOADED, DOWNLOADED, SAME])
        self.assertEqual(card.extract(wii.read_bytes(), b"GZ2E01"), gci(2))
        self.assertEqual(sorted(p.name for p in folder.iterdir() if p.name != "ca.pem"), ["config.ini", "game.save", "version.txt"])

    def test_the_app_tells_what_the_save_has(self):
        _, _, run_switch = self.console("switch", gci(300))
        _, _, run_ds = self.console("3ds")
        run_switch(), run_ds()
        self.assertEqual(self.said, "New save downloaded\n0 300 handheld")

    def test_a_wii_without_the_save(self):
        _, _, run_ds = self.console("3ds", gci(1))
        run_ds()
        wii, folder, run_wii = self.console("wii")
        self.assertEqual(run_wii(), ERROR)
        self.assertIn("memory card", self.said)
        wii.write_bytes(card_without_save())
        self.assertEqual([run_wii(), run_wii()], [DOWNLOADED, SAME])
        self.assertEqual((folder / "backup-1").read_bytes(), card_without_save())

    def test_background_uploads_but_never_replaces(self):
        other, _, run_other = self.console("switch", gci(1))
        save, folder, run = self.console("3ds", gci(1))
        run_other(), run()
        save.write_bytes(gci(2))
        self.assertEqual(run("upload"), UPLOADED)
        self.assertEqual([run_other(), run()], [DOWNLOADED, SAME])
        other.write_bytes(gci(3))
        run_other()
        before = {p.name: p.read_bytes() for p in folder.iterdir()}
        self.assertEqual(run("upload"), DOWNLOADED)
        self.assertEqual({p.name: p.read_bytes() for p in folder.iterdir()}, before)
        self.assertEqual(run(), DOWNLOADED)
        self.assertEqual(save.read_bytes(), gci(3))

    def test_background_leaves_an_interrupted_replacement_alone(self):
        save, folder, run = self.console("3ds")
        (folder / "game.save.new").write_bytes(gci(1))
        run("upload")
        self.assertFalse(save.exists())

    def test_replaced_saves_are_kept(self):
        first, _, run_first = self.console("switch", gci(0))
        _, folder, run_second = self.console("3ds", gci(0))
        run_first()
        for number in range(1, 8):
            run_second()
            first.write_bytes(gci(number))
            self.assertEqual(run_first(), UPLOADED)
        self.assertEqual(run_second(), DOWNLOADED)
        self.assertEqual([(folder / f"backup-{n}").read_bytes() for n in range(1, 6)], [gci(n) for n in (6, 5, 4, 3, 2)])
        self.assertFalse((folder / "backup-6").exists())

    def test_conflict_changes_nothing(self):
        _, _, run_first = self.console("switch", gci(1))
        second, folder, run_second = self.console("3ds", gci(2))
        run_first()
        self.assertEqual([run_second(), run_second()], [CONFLICT, CONFLICT])
        self.assertEqual(second.read_bytes(), gci(2))
        self.assertFalse((folder / "version.txt").exists())

    def test_interrupted_replacement(self):
        for kind, whole, part in (("3ds", gci(1), gci(1)[:5000]), ("wii", raw(gci(1)), raw(gci(1))[:9000])):
            with self.subTest(kind):
                save, folder, run = self.console(kind)
                new = Path(f"{save}.new")
                new.write_bytes(part)
                run()
                self.assertFalse(save.exists() or new.exists())
                new.write_bytes(whole)
                self.assertIn(run(), (SAME, UPLOADED))
                self.assertEqual(save.read_bytes(), whole)

    def test_wrong_key_size_or_region_changes_nothing(self):
        for content, key in ((gci(1), "other"), (gci(1)[:-1], None), (gci(1, game=b"GZ2P"), None)):
            save, _, run = self.console("3ds", content, key=key)
            self.assertEqual(run(), ERROR)
            self.assertEqual(save.read_bytes(), content)
        self.assertEqual(self.said, "The save is from another region")
        self.assertEqual(self.sync("handheld")[1], "same")

    def test_server_off(self):
        save, _, run = self.console("3ds", gci(1), server="http://127.0.0.1:1")
        self.assertEqual((run(), self.said), (ERROR, "The server does not answer"))
        self.assertEqual(save.read_bytes(), gci(1))

    def test_bad_answers_never_touch_the_save(self):
        version = b"X-Dusksync-Action: download\r\nX-Dusksync-Version: " + b"a" * 64 + b"\r\n"
        ok = b"HTTP/1.0 200 OK\r\n"
        answers = {
            "cut": ok + version + b"Content-Length: 32832\r\n\r\n" + gci(2)[:9000],
            "cut without length": ok + version + b"\r\n" + gci(2)[:9000],
            "wrong size": ok + version + b"Content-Length: 5\r\n\r\nhello",
            "other page": b"HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello",
            "tunnel error": b"HTTP/1.1 502 Bad Gateway\r\nContent-Length: 6\r\n\r\n<html>",
            "no version": ok + b"X-Dusksync-Action: uploaded\r\nContent-Length: 0\r\n\r\n",
            "garbage": b"\0" * 100, "empty": b"",
        }
        for name, answer in answers.items():
            with self.subTest(name), socket.create_server(("127.0.0.1", 0)) as server:
                def serve():
                    connection, _ = server.accept()
                    with connection:
                        received = b""
                        while not received.endswith(gci(1)[-64:]) and (data := connection.recv(65536)):
                            received += data
                        connection.sendall(answer)
                threading.Thread(target=serve, daemon=True).start()
                save, folder, run = self.console("3ds", gci(1), server=f"http://127.0.0.1:{server.getsockname()[1]}")
                self.assertEqual(run(), ERROR)
                self.assertEqual(save.read_bytes(), gci(1))
                self.assertFalse((folder / "version.txt").exists())


class HttpsTest(ConsoleTest):
    """The same exchanges through the TLS code of the Wii."""

    def certificate(self, name):
        files = self.folder / f"{name}.pem", self.folder / f"{name}.key"
        subprocess.run(["openssl", "req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1", "-nodes", "-days", "2",
                        "-subj", f"/CN={name}", "-addext", f"subjectAltName=DNS:{name}", "-out", files[0], "-keyout", files[1]],
                       check=True, capture_output=True)
        return files

    def secure(self, name):
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        files = self.certificate(name)
        context.load_cert_chain(*files)
        self.server.socket = context.wrap_socket(self.server.socket, server_side=True)
        return files[0].read_bytes()

    def console(self, kind, content=None, server=None, key=None):
        server = server or f"https://localhost:{self.server.server_address[1]}"
        save, folder, run = super().console(kind, content, server, key)
        if self.trusted:
            (folder / "ca.pem").write_bytes(self.trusted)
        return save, folder, run

    def setUp(self):
        super().setUp()
        self.trusted = self.secure("localhost") if self._testMethodName.startswith(("test_saves", "test_strangers")) else None

    def test_strangers_are_not_trusted(self):
        self.trusted = None
        save, _, run = self.console("3ds", gci(1))
        self.assertEqual((run(), self.said), (ERROR, "The server's certificate is not valid"))
        self.assertEqual(save.read_bytes(), gci(1))

    def test_name_must_match(self):
        self.trusted = self.secure("other.example")
        self.assertEqual((self.console("3ds", gci(1))[2](), self.said), (ERROR, "The server's certificate is not valid"))


for name in dir(HttpsTest):  # only what differs over HTTPS
    if name.startswith("test_") and name not in ("test_saves_travel_between_consoles", "test_strangers_are_not_trusted", "test_name_must_match"):
        setattr(HttpsTest, name, None)
del ServerTest

if __name__ == "__main__":
    unittest.main()
