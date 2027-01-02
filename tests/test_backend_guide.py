"""The programs of docs/backend.md: they compile, pass their tests and answer as the page says, on both backends."""
import http.client
import json
import os
import re
import shutil
import signal
import socket
import ssl
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

from tests.test_network import make_certificates

root = Path(__file__).resolve().parents[1]
nave = root / "build/nave"


@unittest.skipUnless(nave.exists(), "build the compiler with make first")
class BackendGuideTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.place = Path(directory.name)
        (self.place / "std").symlink_to(root / "std")
        page = (root / "docs/backend.md").read_text()
        self.files = dict(re.findall(r'^```nave file="([\w.]+)"\n(.*?)^```$', page, re.S | re.M))
        self.assertEqual(sorted(self.files), ["main.nave", "routes.nave", "small.nave", "store.nave"])
        # Every other program on the page would not be tested.
        self.assertEqual(page.count("```nave"), 4)
        for name, source in self.files.items():
            (self.place / name).write_text(source)

    def start(self, name, backend, *arguments):
        program = self.place / f"{name}.{backend}"
        if not program.exists():
            subprocess.run([nave, "build", self.place / f"{name}.nave", "--backend", backend, "-o", program], check=True)
        process = subprocess.Popen([program, *map(str, arguments)], stdout=subprocess.PIPE, text=True)
        self.addCleanup(process.communicate)
        self.addCleanup(process.terminate)
        return process

    def call(self, port, method, path, body=None, token="", context=None):
        client = http.client.HTTPSConnection("localhost", port, timeout=20, context=context) if context else http.client.HTTPConnection("127.0.0.1", port, timeout=20)
        client.request(method, path, body if body is None else json.dumps(body), {"Authorization": f"Bearer {token}"} if token else {})
        answer = client.getresponse()
        data = answer.read().decode()
        client.close()
        return answer.status, data

    def test_programs(self):
        done = subprocess.run([nave, "test", self.place / "main.nave", "--all"], capture_output=True, text=True, timeout=60)
        self.assertEqual((done.returncode, done.stdout), (0, "OK, 2 tests\n"), done.stderr)
        secure = None
        if shutil.which("openssl"):
            make_certificates(self.place)
            secure = ssl.create_default_context(cafile=self.place / "ca.pem")
            secure.verify_flags &= ~ssl.VERIFY_X509_STRICT
        for backend in ("native", "c"):
            for context in (None, secure) if secure else (None,):
                with self.subTest(backend=backend, secure=bool(context)):
                    file = self.place / f"{backend}{bool(context)}.db"
                    process = self.start("main", backend, 0, file, *((self.place / "good.pem", self.place / "key.pem") if context else ("", "")))
                    line = process.stdout.readline()
                    self.assertRegex(line, r"^Listening on port \d+$")
                    port = int(line.split()[-1])
                    call = lambda *arguments: self.call(port, *arguments, context=context)
                    tokens = []
                    for number, name in enumerate(("ann", "bob"), 1):
                        form = {"name": name, "password": "correct horse"}
                        self.assertEqual(call("POST", "/register", form), (201, f'{{"id":{number}}}'))
                        status, body = call("POST", "/login", form)
                        self.assertEqual(status, 200)
                        tokens.append(json.loads(body)["token"])
                    ann, bob = tokens
                    self.assertEqual(call("POST", "/notes", {"content": "Buy tea"}, ann), (201, '{"id":1,"content":"Buy tea"}'))
                    self.assertEqual(call("GET", "/notes", None, ann), (200, '[{"id":1,"content":"Buy tea"}]'))
                    self.assertEqual(call("GET", "/notes", None, bob), (200, "[]"))
                    self.assertEqual(call("DELETE", "/notes/1", None, bob)[0], 404)
                    self.assertEqual(call("DELETE", "/notes/1", None, ann), (204, ""))
                    for request, status in ((("GET", "/notes"), 401), (("GET", "/", None, ann), 404), (("PUT", "/notes", None, ann), 404), (("POST", "/notes", {}, ann), 422),
                                            (("POST", "/notes", {"content": " "}, ann), 422), (("POST", "/login", {"name": "ann", "password": "wrong"}), 401), (("POST", "/login", {}), 422)):
                        self.assertEqual(call(*request)[0], status, request)
                    self.assertRegex(process.stdout.readline(), r"^POST /register 201 \d+ us$")

    def test_smallest(self):
        # The page uses port 8080, which may be in use here.
        with socket.create_server(("127.0.0.1", 0)) as free:
            port = free.getsockname()[1]
        self.start("small", "native", port)
        for _ in range(100):
            try:
                answer = self.call(port, "GET", "/tea")
                break
            except ConnectionRefusedError:
                time.sleep(0.02)
        self.assertEqual(answer, (200, "You asked for /tea"))


    def test_stopping(self):
        """Stopping nave run also stops the program and its workers, and leaves no files."""
        temporary = self.place / "temporary"
        temporary.mkdir()
        for backend in ("native", "c"):
            for sign in (signal.SIGINT, signal.SIGTERM, signal.SIGKILL):
                with self.subTest(backend=backend, sign=sign):
                    process = subprocess.Popen([nave, "run", self.place / "main.nave", "--backend", backend, "0", self.place / "stop.db", "", ""],
                                               stdout=subprocess.PIPE, text=True, env={**os.environ, "TMPDIR": str(temporary), "NAVE_CACHE": ""})
                    self.assertIn("Listening", process.stdout.readline())
                    process.send_signal(sign)
                    # The pipe only ends when no process has it any more.
                    process.communicate(timeout=10)
                    self.assertEqual(process.returncode, -sign)
                    self.assertEqual(list(temporary.iterdir()), [])


if __name__ == "__main__":
    unittest.main()
