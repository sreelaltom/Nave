"""Hashes, passwords, accounts and the example that uses them, on both backends."""
import concurrent.futures
import contextlib
import hashlib
import hmac
import http.client
import json
from pathlib import Path
import random
import sqlite3
import subprocess
import tempfile
import time
import unittest

root = Path(__file__).resolve().parents[1]
nave = root / "build/nave"

# Each line holds a text, a key, a salt in digits and a number of rounds.
HASHES = """
import "std/crypto.nave" as crypto
import "std/io.nave" as io
import "std/text.nave" as text

unit Each
    lines: List[Text]
    out List[Text]
    var output = List[Text]()
    for line in lines
        let part = splitText(line, "|")
        if size(part) == 4
            let rounds = text.ParseInt(part[3]).value
            set output = append(output, crypto.Sha256(part[0]))
            set output = append(output, crypto.Sign(part[1], part[0]))
            set output = append(output, crypto.StretchHex(part[0], part[2], rounds))
            set output = append(output, crypto.SignHex(part[2], part[2]))
            set output = append(output, crypto.HashHex("SHA1", part[2]) + crypto.HashHex("SHA512", part[2]))
            set output = append(output, toText(crypto.Same(part[0], part[1])) + toText(crypto.Same(part[1], part[1])))
        end
    end
    => output
end

unit Main
    password: Text
    uses clock, console
    out Text
    let input = io.ReadAll()
    do io.Write(text.JoinLines(Each(splitText(input.value, "\\n"))) + "\\n")
    let first = crypto.HashPassword(password)
    let second = crypto.HashPassword(password)
    let token = crypto.Random(32)
    let none = crypto.Random(0)
    let many = crypto.Random(257)
    do io.WriteLine(text.Join([first, second, token, none + many + "."], " "))
    var wrong = [password + " ", "", "x"]
    var texts = ["", "$$$$", "scrypt$15$3$zz$" + text.Repeat("0", 64), "scrypt$99$3$00$" + text.Repeat("0", 64), "scrypt$a$b$00$" + text.Repeat("0", 64), text.Slice(first, 0, size(first) - 1)]
    var results = [toText(crypto.CheckPassword(password, first) and crypto.CheckPassword(password, second))]
    for one in wrong
        set results = append(results, toText(crypto.CheckPassword(one, first)))
    end
    for one in texts
        set results = append(results, toText(crypto.CheckPassword(password, one)))
    end
    => text.Join(results, " ") + crypto.HashHex("SHA256", "0") + crypto.HashHex("SHA256", "AB") + crypto.HashHex("nothing", "00") + crypto.StretchHex("a", "00", 0)
end
"""


@unittest.skipUnless(nave.exists(), "build the compiler with make first")
class AccountTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        directory = tempfile.TemporaryDirectory()
        cls.addClassCleanup(directory.cleanup)
        cls.place = Path(directory.name)
        (cls.place / "std").symlink_to(root / "std")
        (cls.place / "hashes.nave").write_text(HASHES)
        jobs = [subprocess.Popen([nave, "build", source, "--backend", backend, "-o", cls.place / f"{name}.{backend}"])
                for name, source in (("hashes", cls.place / "hashes.nave"), ("accounts", root / "examples/accounts/main.nave")) for backend in ("native", "c")]
        for job in jobs:
            if job.wait():
                raise AssertionError(job.args)

    def each(self, test):
        for backend in ("native", "c"):
            with self.subTest(backend=backend):
                test(backend)

    def test_hashes(self):
        """The same results as Python, for texts of all sizes."""
        draw = random.Random(3)
        letters = "ab \u00e9\u4e2d\U0001f600Z09"
        cases = [("", "", "", 1), ("x" * 1000, "k" * 200, "ab" * 300, 2)]
        for size in range(60):
            text, key = ("".join(draw.choice(letters) for _ in range(n)) for n in (size, draw.randrange(80)))
            cases.append((text, key, draw.randbytes(draw.randrange(70)).hex(), draw.randrange(1, 50)))
        expected = []
        for text, key, salt, rounds in cases:
            data, secret, grain = text.encode(), key.encode(), bytes.fromhex(salt)
            expected += [hashlib.sha256(data).hexdigest(), hmac.digest(secret, data, "sha256").hex(), hashlib.pbkdf2_hmac("sha256", data, grain, rounds).hex(),
                         hmac.digest(grain, grain, "sha256").hex(), hashlib.sha1(grain).hexdigest() + hashlib.sha512(grain).hexdigest(),
                         ("true" if text == key else "false") + "true"]

        def test(backend):
            password = "pass w\u00f6rd \U0001f600"
            done = subprocess.run([self.place / f"hashes.{backend}", password], input="\n".join("|".join(map(str, case)) for case in cases), capture_output=True, text=True, timeout=60)
            self.assertEqual((done.returncode, done.stderr), (0, ""))
            lines = done.stdout.split("\n")
            self.assertEqual(lines[:-3], expected)
            first, second, token, none = lines[-3].split(" ")
            self.assertEqual((none, len(token), first != second), (".", 64, True))
            for stored in (first, second):
                name, cost, turns, salt, digest = stored.split("$")
                self.assertEqual((name, cost, turns, len(salt)), ("scrypt", "15", "3", 32))
                self.assertEqual(hashlib.scrypt(password.encode(), salt=bytes.fromhex(salt), n=2**15, r=8, p=3, maxmem=2**27, dklen=32).hex(), digest)
            self.assertEqual(lines[-2], "true" + " false" * 9)
        self.each(test)

    @contextlib.contextmanager
    def server(self, backend):
        with tempfile.TemporaryDirectory() as directory:
            file = Path(directory) / "accounts.db"
            process = subprocess.Popen([self.place / f"accounts.{backend}", "0", file], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
            try:
                port = int(process.stdout.readline().strip().rsplit(":", 1)[1])

                def call(method, path, body=None, **headers):
                    client = http.client.HTTPConnection("127.0.0.1", port, timeout=20)
                    client.request(method, path, body if body is None or isinstance(body, str) else json.dumps(body), headers)
                    answer = client.getresponse()
                    data = answer.read()
                    client.close()
                    call.cookie = answer.headers["Set-Cookie"]
                    return answer.status, json.loads(data) if data else None
                yield call, file
                self.assertIsNone(process.poll())
            finally:
                process.terminate()
                error = process.communicate()[1]
            self.assertEqual(error, "")

    def test_accounts(self):
        def test(backend):
            with self.server(backend) as (call, file):
                ann = {"name": " Ann ", "password": "correct horse"}
                refused = (401, {"error": "wrong name or password"})
                outside = (401, {"error": "not logged in"})
                self.assertEqual(call("GET", "/me"), outside)
                self.assertEqual(call("POST", "/register", ann), (201, {"id": 1}))
                self.assertEqual(call("POST", "/register", {"name": "ANN", "password": "something else"}), (409, {"error": "the name is taken"}))
                for name, password, status in (("", "12345678", 422), ("x" * 101, "12345678", 422), ("bob", "1234567", 422), ("bob", "1" * 201, 422), ("bob", 5, 400)):
                    self.assertEqual(call("POST", "/register", {"name": name, "password": password})[0], status)
                self.assertEqual(call("POST", "/login", "{")[0], 400)
                self.assertEqual(call("POST", "/login", {"name": "x" * 1000, "password": "12345678"}), refused)
                status, body = call("POST", "/login", {"name": "ann", "password": "correct horse"})
                token = body["token"]
                self.assertRegex(call.cookie, f"^session={token}; Max-Age=2592000; Path=/; Secure; HttpOnly; SameSite=Lax$")
                for headers in ({"Cookie": f"session={token}"}, {"Cookie": f"a=b;  session={token}; c"}, {"Authorization": f"Bearer {token}"}):
                    self.assertEqual(call("GET", "/me", **headers), (200, {"id": 1, "name": "Ann"}))
                for headers in ({"Cookie": f"session={token}0"}, {"Cookie": f"xsession={token}"}, {"Cookie": "session="}, {"Authorization": f"Basic {token}"}, {"Authorization": "Bearer "},
                                {"Cookie": "session=' OR 1=1 --"}):
                    self.assertEqual(call("GET", "/me", **headers), outside)
                # The file holds neither passwords nor tokens.
                with contextlib.closing(sqlite3.connect(file, isolation_level=None)) as database:
                    stored = "\n".join(database.iterdump())
                    self.assertNotIn("correct horse", stored)
                    self.assertNotIn(token, stored)
                    self.assertIn(hashlib.sha256(token.encode()).hexdigest(), stored)
                    # Old logins end, and logging out ends one of them.
                    other = call("POST", "/login", {"name": "Ann", "password": "correct horse"})[1]["token"]
                    self.assertEqual(call("POST", "/logout", Cookie=f"session={other}"), (204, None))
                    self.assertIn("Max-Age=0", call.cookie)
                    self.assertEqual(call("GET", "/me", Cookie=f"session={other}"), outside)
                    self.assertEqual(call("GET", "/me", Cookie=f"session={token}")[0], 200)
                    expires = database.execute("SELECT expires FROM nave_sessions").fetchone()[0]
                    self.assertAlmostEqual(expires / 1000, time.time() + 30 * 86400, delta=60)
                    database.execute("UPDATE nave_sessions SET expires = ?", [int(time.time() * 1000) - 1])
                    self.assertEqual(call("GET", "/me", Cookie=f"session={token}"), outside)
        self.each(test)

    def test_guessing(self):
        """Ten wrong passwords lock a name, also when they come at once, and the lock ends."""
        def test(backend):
            with self.server(backend) as (call, file):
                call("POST", "/register", {"name": "ann", "password": "correct horse"})
                with concurrent.futures.ThreadPoolExecutor(14) as pool:
                    answers = list(pool.map(lambda i: call("POST", "/login", {"name": "ann", "password": f"wrong {i}"})[0], range(14)))
                self.assertEqual((answers.count(401), answers.count(429)), (10, 4))
                right = {"name": "ANN", "password": "correct horse"}
                self.assertEqual(call("POST", "/login", right), (429, {"error": "too many attempts, wait a minute"}))
                with contextlib.closing(sqlite3.connect(file, isolation_level=None)) as database:
                    for _ in range(2):
                        database.execute("UPDATE nave_attempts SET last = last - 61000")
                        self.assertEqual(call("POST", "/login", {"name": "ann", "password": "wrong"})[0], 401)
                        self.assertEqual(call("POST", "/login", right)[0], 429)
                    database.execute("UPDATE nave_attempts SET last = last - 61000")
                    self.assertEqual(call("POST", "/login", right)[0], 200)
                    self.assertEqual(database.execute("SELECT count(*) FROM nave_attempts").fetchone()[0], 0)
                    # An unknown name is not faster, which would show that it is unknown.
                    times = {}
                    for name in ("ann", "nobody") * 3:
                        start = time.perf_counter()
                        self.assertEqual(call("POST", "/login", {"name": name, "password": "wrong"})[0], 401)
                        times.setdefault(name, []).append(time.perf_counter() - start)
                    self.assertGreater(min(times["nobody"]), min(times["ann"]) * 0.7)
        self.each(test)

    def test_passwords(self):
        """The units that the example does not use."""
        (self.place / "units.nave").write_text('''
import "std/accounts.nave" as accounts
import "std/sqlite.nave" as sqlite

unit Main
    uses files, clock
    out Text
    let database = try sqlite.Open(":memory:") else error
    do try accounts.Setup(database) else error
    do try accounts.Setup(database) else error
    let id = try accounts.Register(database, "ann", "first password") else error
    let token = try accounts.Login(database, "ann", "first password") else error
    let user = try accounts.UserOf(database, token) else error
    let wrong = accounts.ChangePassword(database, user, "no", "second password")
    let short = accounts.ChangePassword(database, user, "first password", "second")
    let kept = accounts.UserOf(database, token)
    let changed = accounts.ChangePassword(database, user, "first password", "second password")
    let ended = accounts.UserOf(database, token)
    let old = accounts.Login(database, "ann", "first password")
    let new = accounts.Login(database, "ann", "second password")
    let nobody = accounts.SetPassword(database, 9, "second password")
    let removed = accounts.Remove(database, id)
    let gone = accounts.UserOf(database, new.value)
    let rows = sqlite.Query(database, "SELECT * FROM nave_sessions", [])
    let first = wrong.error + ";" + short.error + ";" + toText(kept.ok) + ";" + toText(changed.ok) + ";" + ended.error + ";" + old.error
    => first + ";" + toText(new.ok) + ";" + nobody.error + ";" + toText(removed.value) + ";" + gone.error + ";" + toText(size(rows.value))
end
''')

        def test(backend):
            done = subprocess.run([nave, "run", self.place / "units.nave", "--backend", backend], capture_output=True, text=True, timeout=60)
            self.assertEqual(done.stdout + done.stderr, "wrong name or password;the password must have 8 to 200 characters;true;true;"
                             "not logged in;wrong name or password;true;no such user;1;not logged in;0\n")
        self.each(test)


if __name__ == "__main__":
    unittest.main()
