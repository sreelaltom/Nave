"""The PostgreSQL library with a server that follows the protocol strictly, and with a real one when it is installed."""
import base64
import hashlib
import hmac
import os
from pathlib import Path
import shutil
import socket
import ssl
import struct
import subprocess
import tempfile
import threading
import time
import unittest

from tests.test_network import make_certificates

root = Path(__file__).resolve().parents[1]
nave = root / "build/nave"
BINARIES = sorted(Path("/usr/lib/postgresql").glob("*/bin/initdb")) or [Path(p) for p in [shutil.which("initdb")] if p]
FAR = "127.0.0.2"  # Means this computer, but is not one of the local names.
SHOW = """
import "std/core.nave" as core
import "std/postgres.nave" as postgres
import "std/sqlite.nave" as sqlite

unit Show
    rows: sqlite.ResultRows
    out Text
    if not rows.ok
        => "error: " + rows.error + "\\n"
    end
    var lines = [toText(size(rows.value)) + " rows\\n"]
    for row in rows.value
        for value in row.values
            set lines = append(lines, value.kind + " " + toText(value.number) + " " + toText(value.decimal) + " " + value.text + "|")
        end
        set lines = append(lines, joinText(row.columns, ",") + "\\n")
    end
    => joinText(lines, "")
end
"""
ASK = SHOW + """
unit Main
    url: Text
    sql: Text
    value: Text
    wait: Int
    uses network, clock
    out Text
    let opened = try postgres.Open(url) else error
    let database = postgres.Database(opened, timeout: wait)
    let rows = postgres.Query(database, sql, [value, 5, 0.5, true, sqlite.Null(), sqlite.OfBytes([0, 255])])
    let done = postgres.Script(database, sql)
    let run = postgres.Run(database, sql, [])
    let closed = postgres.Close(database)
    => Show(rows) + done.error + ";" + toText(run.value) + run.error + ";" + toText(closed)
end
"""
REAL = SHOW + """
record Item
    id: Int
    name: Text
    price: Decimal
    sold: Bool
    note: core.MaybeText
end

unit Insert
    database: postgres.Database
    name: Text
    uses network
    out core.ResultInt
    do try postgres.Run(database, "INSERT INTO items (name, price, sold) VALUES ($1, $2, $3)", [name, 2.5, true])
    => postgres.Run(database, "INSERT INTO items (name, price, sold) VALUES ($1, $2, $3)", [name, 1, false])
end

unit Together
    database: postgres.Database
    name: Text
    uses network
    out Text
    do try postgres.Begin(database) else error
    let inserted = Insert(database, name)
    let finished = postgres.Finish(database, inserted.ok)
    => toText(inserted.ok) + " " + toText(finished.ok) + " " + inserted.error + "\\n"
end

unit Main
    url: Text
    name: Text
    uses network, clock
    out Text
    let database = try postgres.Open(url) else error
    let encrypted = postgres.Query(database, "SELECT ssl FROM pg_stat_ssl WHERE pid = pg_backend_pid()", [])
    let columns = "id SERIAL PRIMARY KEY, name TEXT NOT NULL CHECK (name <> ''), price NUMERIC(10,2), sold BOOLEAN NOT NULL, note TEXT, data BYTEA, big BIGINT, at DATE"
    do try postgres.Script(database, "DROP TABLE IF EXISTS items; CREATE TABLE items (" + columns + ")") else error
    let sql = "INSERT INTO items (name, price, sold, note, data, big, at) VALUES ($1, $2, $3, $4, $5, $6, $7) RETURNING id"
    let first = postgres.Query(database, sql, [name, 12.34, true, sqlite.Null(), sqlite.OfBytes([0, 92, 255]), -9007199254740993, "2026-02-28"])
    let all = postgres.Query(database, "SELECT * FROM items WHERE name = $1 AND price = $2", [name, 12.34])
    let more = Together(database, "b")
    let less = Together(database, "")
    let changed = postgres.Run(database, "UPDATE items SET note = $1 WHERE price < $2", ["cheap", 5])
    let wrong = postgres.Query(database, "SELECT nothing FROM items", [])
    let missing = postgres.Query(database, "SELECT * FROM items WHERE id = $1", [])
    let copied = postgres.Script(database, "COPY items FROM STDIN")
    let twice = postgres.Run(database, "COPY items FROM STDIN", [])
    let rows = postgres.Query(database, "SELECT id, name, price, sold, note FROM items ORDER BY id", [])
    let items = List[Item](rows.value)
    let many = postgres.Query(database, "SELECT i, repeat('x', 300) AS filler FROM generate_series(1, 20000) AS i", [])
    let closed = postgres.Close(database)
    let late = postgres.Run(database, "SELECT 1", [])
    let errors = copied.error + "\\n" + twice.error + "\\n" + late.error + "\\n"
    => Show(encrypted) + Show(first) + Show(all) + more + less + toText(changed.value) + "\\n" + Show(wrong) + Show(missing) + toJson(items) + "\\n" + toText(size(many.value)) + "\\n" + errors
end
"""


def message(kind, body=b""):
    return kind + struct.pack("!I", len(body) + 4) + body


def failure(text, code="XX000"):
    return message(b"E", b"SERROR\0VERROR\0C" + code.encode() + b"\0M" + text.encode() + b"\0\0")


def columns(*named):
    return message(b"T", struct.pack("!H", len(named)) + b"".join(name.encode() + b"\0" + struct.pack("!IHIhih", 9, 1, kind, -1, -1, 0) for name, kind in named))


def row(*values):
    return message(b"D", struct.pack("!H", len(values)) + b"".join(struct.pack("!i", -1) if v is None else struct.pack("!I", len(v)) + v for v in values))


READY = message(b"Z", b"I")


class Server:
    """Answers one client. login is a way to log in, and answer gets each statement and gives messages."""
    def __init__(self, login="scram", answer=None, password="p\u00e4ss @:/", secure=None, encrypt=None, pieces=False, rounds=4096):
        self.login, self.answer, self.password, self.secure, self.encrypt, self.pieces, self.rounds = login, answer, password, secure, encrypt, pieces, rounds
        self.listener = socket.create_server(("127.0.0.1", 0))
        self.port = self.listener.getsockname()[1]
        self.seen, self.problem = [], None
        self.thread = threading.Thread(target=self.run, daemon=True)
        self.thread.start()

    def finish(self):
        self.thread.join(20)
        if self.problem:
            raise self.problem
        return self.seen

    def run(self):
        try:
            with self.listener, self.listener.accept()[0] as self.client:
                self.client.settimeout(10)
                self.serve()
                self.client.close()
        except (ConnectionError, EOFError):
            self.seen.append("gone")
        except Exception as error:
            self.problem = error

    def take(self, size):
        data = b""
        while len(data) < size:
            part = self.client.recv(size - len(data))
            if not part:
                raise EOFError
            data += part
        return data

    def put(self, data):
        for at in range(0, len(data), 1) if self.pieces else ():
            self.client.sendall(data[at:at+1])
        if not self.pieces:
            self.client.sendall(data)

    def message(self, kind):
        found = self.take(1)
        size, = struct.unpack("!I", self.take(4))
        body = self.take(size - 4)
        assert found == kind, (found, kind, body)
        return body

    def serve(self):
        size, version = struct.unpack("!II", self.take(8))
        if version == 80877103:
            assert size == 8
            if not self.encrypt:
                self.put(b"N")
                version, size = struct.unpack("!II", self.take(8))
            self.put(b"S")
            self.client = self.encrypt.wrap_socket(self.client, server_side=True)
            size, version = struct.unpack("!II", self.take(8))
            self.seen.append("encrypted")
        assert version == 196608
        fields = self.take(size - 8).split(b"\0")
        assert fields == [b"user", b"us er", b"database", "d\u00e4ta".encode(), b"client_encoding", b"UTF8", b"", b""], fields
        if not self.greet():
            return
        self.put(message(b"R", b"\0\0\0\0") + message(b"S", b"server_version\x0018\0") + message(b"N", b"SNOTICE\0Mhello\0\0") + message(b"K", b"\0" * 8) + READY)
        while True:
            kind = self.take(1)
            size, = struct.unpack("!I", self.take(4))
            body = self.take(size - 4)
            if kind == b"X":
                return
            if kind == b"Q":
                assert body[-1:] == b"\0" and body.count(b"\0") == 1
                self.seen.append(("script", body[:-1].decode()))
                self.reply(self.answer("script", body[:-1].decode(), []), True)
                continue
            assert kind == b"P", kind
            name, sql, types = body.split(b"\0", 2)
            assert name == b"" and types == b"\0\0"
            bound = self.message(b"B")
            assert bound[:4] == b"\0\0\0\0"
            count, = struct.unpack("!H", bound[4:6])
            at, values = 6, []
            for _ in range(count):
                length, = struct.unpack("!i", bound[at:at+4])
                at += 4
                values.append(None if length < 0 else bound[at:at+length])
                at += max(length, 0)
            assert bound[at:] == b"\0\0"
            assert self.message(b"D") == b"P\0"
            assert self.message(b"E") == b"\0" * 5
            self.seen.append(("query", sql.decode(), values))
            self.reply(self.answer("query", sql.decode(), values), False)
            assert self.message(b"S") == b""
            self.put(READY)

    def reply(self, messages, simple):
        self.put(b"" if simple else message(b"1") + message(b"2"))
        self.put(messages)
        if b"G\0\0\0\x07" in messages:
            # Sync is ignored while the server waits for data, as with a real one.
            if not simple:
                assert self.message(b"S") == b""
            assert b"COPY" in self.message(b"f")
            self.put(failure("COPY from stdin failed", "57014"))
        if simple:
            self.put(READY)

    def greet(self):
        password = self.password.encode()
        if self.login == "none":
            return True
        if self.login == "refuse":
            self.put(failure("no such role", "28000"))
            return False
        if self.login in ("clear", "md5"):
            self.put(message(b"R", struct.pack("!I", 3) if self.login == "clear" else struct.pack("!I", 5) + b"\xff\0sa"))
            expected = password if self.login == "clear" else b"md5" + hashlib.md5(hashlib.md5(password + b"us er").hexdigest().encode() + b"\xff\0sa").hexdigest().encode()
            assert self.message(b"p") == expected + b"\0"
            return True
        if self.login == "kerberos":
            self.put(message(b"R", struct.pack("!I", 7)))
            return False
        self.put(message(b"R", struct.pack("!I", 10) + b"SCRAM-SHA-256-PLUS\0SCRAM-SHA-256\0\0"))
        name, rest = self.message(b"p").split(b"\0", 1)
        assert name == b"SCRAM-SHA-256" and struct.unpack("!I", rest[:4])[0] == len(rest) - 4
        first = rest[4:].decode()
        assert first.startswith("n,,n=,r=")
        nonce, salt = first[8:], os.urandom(16)
        whole = nonce + base64.b64encode(os.urandom(18)).decode() if self.login != "echo" else nonce
        challenge = f"r={whole},s={base64.b64encode(salt).decode()},i={self.rounds}"
        self.put(message(b"R", struct.pack("!I", 11) + challenge.encode()))
        final = self.message(b"p").decode()
        salted = hashlib.pbkdf2_hmac("sha256", password, salt, self.rounds)
        sign = lambda key, text: hmac.digest(key, text.encode() if isinstance(text, str) else text, "sha256")
        everything = f"{first[3:]},{challenge},c=biws,r={whole}"
        key = sign(salted, "Client Key")
        proof = bytes(a ^ b for a, b in zip(key, sign(hashlib.sha256(key).digest(), everything)))
        if final != f"c=biws,r={whole},p={base64.b64encode(proof).decode()}":
            self.put(failure("password authentication failed", "28P01"))
            return False
        signature = base64.b64encode(sign(sign(salted, "Server Key"), everything)).decode()
        self.put(message(b"R", struct.pack("!I", 12) + b"v=" + (signature if self.login == "scram" else "AAAA").encode()))
        return True


@unittest.skipUnless(nave.exists(), "build the compiler with make first")
class PostgresTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        directory = tempfile.TemporaryDirectory()
        cls.addClassCleanup(directory.cleanup)
        cls.place = Path(directory.name)
        (cls.place / "std").symlink_to(root / "std")
        cls.certificates = cls.place / "certificates"
        cls.certificates.mkdir()
        make_certificates(cls.certificates)
        (cls.certificates / "names").write_text(f"subjectAltName=IP:{FAR}\n")
        subprocess.run(["openssl", "x509", "-req", "-in", "request.pem", "-CA", "ca.pem", "-CAkey", "ca.key", "-out", "two.pem", "-extfile", "names", "-days", "2"],
                       check=True, capture_output=True, cwd=cls.certificates)
        jobs = []
        for name, source in (("ask", ASK), ("real", REAL)):
            (cls.place / f"{name}.nave").write_text(source)
            for backend in ("native", "c"):
                jobs.append(subprocess.Popen([nave, "build", cls.place / f"{name}.nave", "--backend", backend, "-o", cls.place / f"{name}.{backend}"]))
        for job in jobs:
            if job.wait():
                raise AssertionError(job.args)

    def each(self, test):
        for backend in ("native", "c"):
            with self.subTest(backend=backend):
                test(backend)

    def ask(self, backend, server, sql="x", value="v", login="us%20er:p%C3%A4ss%20%40%3A%2F", host="127.0.0.1", end="", wait=10000, **environment):
        url = f"postgres://{login}@{host}:{server.port}/d%C3%A4ta{end}"
        done = subprocess.run([self.place / f"ask.{backend}", url, sql, value, str(wait)], capture_output=True, text=True, timeout=30, env={**os.environ, **environment})
        self.assertEqual((done.returncode, done.stderr), (0, ""))
        return done.stdout.rstrip("\n").replace(f"{host}:{server.port}", "HOST")

    def test_values(self):
        data = columns(("a", 23), ("b", 25), ("b\u00e9", 1700), ("c", 16), ("d", 17), ("e", 701), ("f", 20), ("g", 1082))
        data += row(b"-5", "\u00e4 \U0001f600".encode(), b"1.25", b"t", b"\\x00ff", b"NaN", b"9223372036854775807", b"2026-02-28")
        data += row(None, b"", None, b"f", b"\\x", b"1e-3", b"0", None) + message(b"C", b"SELECT 2\0")

        def test(backend):
            for pieces in (False, True):
                server = Server(answer=lambda *_: data, pieces=pieces)
                output = self.ask(backend, server, sql="SELECT '$1' -- \u00e9", value="'; DROP \u00e4")
                expected = ("2 rows\nint -5 0 |text 0 0 \u00e4 \U0001f600|decimal 0 1.25 |int 1 0 |bytes 0 0 00ff|text 0 0 NaN|int 9223372036854775807 0 |text 0 0 2026-02-28|a,b,b\u00e9,c,d,e,f,g\n"
                            "null 0 0 |text 0 0 |null 0 0 |int 0 0 |bytes 0 0 |decimal 0 0.001 |int 0 0 |null 0 0 |a,b,b\u00e9,c,d,e,f,g\n;2;true")
                self.assertEqual(output, expected)
                self.assertEqual(server.finish(), [("query", "SELECT '$1' -- \u00e9", ["'; DROP \u00e4".encode(), b"5", b"0.5", b"1", None, b"\\x00ff"]),
                                                   ("script", "SELECT '$1' -- \u00e9"), ("query", "SELECT '$1' -- \u00e9", [])])
        self.each(test)

    def test_logins(self):
        def test(backend):
            done = message(b"C", b"INSERT 0 7\0")
            for login in ("none", "scram", "md5", "clear"):
                server = Server(login, lambda *_: done)
                self.assertEqual(self.ask(backend, server), "0 rows\n;7;true", login)
                server.finish()
            for login, answer in (("refuse", "no such role (28000)"), ("liar", "the server does not know the password"), ("echo", "the server sent an invalid login challenge"),
                                  ("kerberos", "the server asks for a login that is not supported, number 7")):
                server = Server(login)
                self.assertEqual(self.ask(backend, server), "HOST: " + answer)
                server.finish()
            server = Server("scram")
            self.assertEqual(self.ask(backend, server, login="us%20er:wrong"), "HOST: password authentication failed (28P01)")
            server = Server("scram", rounds=100)
            self.assertEqual(self.ask(backend, server), "HOST: the server sent an invalid login challenge")
        self.each(test)

    def test_failures(self):
        def test(backend):
            # An error ends one statement, and the next one works.
            server = Server(answer=lambda kind, *_: failure("bad \u00e9", "42601") + failure("second") if kind == "query" else message(b"C", b"CREATE TABLE\0") + message(b"I"))
            self.assertEqual(self.ask(backend, server), "error: bad \u00e9 (42601)\n;0bad \u00e9 (42601);true")
            server.finish()
            # Copying needs data that the library does not send.
            server = Server(answer=lambda *_: message(b"G", b"\0\0\0"))
            self.assertEqual(self.ask(backend, server), "error: COPY from stdin failed (57014)\nCOPY from stdin failed (57014);0COPY from stdin failed (57014);true")
            server.finish()
            # After a wrong or missing answer, the connection is closed.
            closed = "connection lost: connection is not open"
            for data, problem in ((columns(("a", 25)) + row(b"\xff"), "not valid UTF-8 text"), (columns(("a", 25)) + b"D\0\0\1\0\0\1\0\0", "timed out")):
                server = Server(answer=lambda *_: data)
                self.assertEqual(self.ask(backend, server, wait=300), f"error: connection lost: {problem}\n{closed};0{closed};false")
            # Not PostgreSQL at all.
            server = Server("none")
            server.greet = lambda: server.put(b"HTTP/1.1 400 Bad Request\r\n\r\n")
            self.assertIn("the server does not answer as PostgreSQL does", self.ask(backend, server))
        self.each(test)

    def test_addresses(self):
        def test(backend):
            form = "the address is not like postgres://user:password@host:5432/name"
            for url, error in (("http://a@b/c", form), ("a", form), ("postgres://b/c", "the address must have one @. Write one in a password as %40"), ("postgres://a@b", form),
                               ("postgres://a@b/", "the address needs a user, a host and the name of the database"), ("postgres://a@b:x/c", "the address needs a user, a host and the name of the database"),
                               ("postgres://a@b/c?x=1", "unknown option x"), ("postgresql://a@127.0.0.1:1/c", "127.0.0.1:1: Connection refused"), ("postgresql://a@[::1]:1/c", "::1:1: ")):
                done = subprocess.run([self.place / f"ask.{backend}", url, "", "", "1"], capture_output=True, text=True, timeout=10)
                self.assertTrue(done.stdout.startswith(error), (url, done.stdout))
        self.each(test)

    @unittest.skipUnless(shutil.which("openssl"), "needs the openssl command for certificates")
    def test_encryption(self):
        """Another computer is only reached with encryption."""
        certificates, host = self.certificates, FAR

        def listen(**settings):
            server = Server.__new__(Server)
            original = socket.create_server
            try:
                socket.create_server = lambda *_: original((host, 0))
                server.__init__(**settings)
            finally:
                socket.create_server = original
            return server

        def test(backend):
            trust = {"SSL_CERT_FILE": str(certificates / "ca.pem")}
            done = lambda *_: message(b"C", b"DELETE 3\0")
            for name, answer in (("two", "0 rows\n;3;true"), ("unknown", "HOST: the certificate was refused: ")):
                context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
                context.load_cert_chain(certificates / f"{name}.pem", certificates / "key.pem")
                for login in ("scram", "clear"):
                    server = listen(login=login, encrypt=context, answer=done)
                    self.assertTrue(self.ask(backend, server, host=host, **trust).startswith(answer))
                    if name == "two":
                        self.assertEqual(server.finish()[0], "encrypted")
            self.assertEqual(self.ask(backend, listen(), host=host), "HOST: the server offers no encryption. End the address with ?sslmode=disable to connect without it")
            self.assertEqual(self.ask(backend, listen(answer=done), host=host, end="?sslmode=disable"), "0 rows\n;3;true")
            self.assertEqual(self.ask(backend, listen(login="clear"), host=host, end="?sslmode=disable"), "HOST: the server asks for the password over a connection without encryption")
        self.each(test)

    @unittest.skipUnless(BINARIES and os.getuid(), "needs the PostgreSQL server")
    def test_real_server(self):
        binaries = BINARIES[-1].parent
        data = self.place / "data"
        password = self.place / "password"
        password.write_text("s\u00e4cret @")
        for method in ("scram-sha-256", "md5"):
            shutil.rmtree(data, ignore_errors=True)
            subprocess.run([binaries / "initdb", "-D", data, "-U", "me", "-A", method, "--pwfile", password, "-E", "UTF8", "--locale=C", "-c", f"password_encryption={method}"], check=True, capture_output=True)
            with socket.create_server(("127.0.0.1", 0)) as free:
                port = free.getsockname()[1]
            process = subprocess.Popen([binaries / "postgres", "-D", data, "-p", str(port), "-k", str(self.place), "-c", "fsync=off", "-c", "listen_addresses=*", "-c", "ssl=on",
                                        "-c", f"ssl_cert_file={self.certificates / 'two.pem'}", "-c", f"ssl_key_file={self.certificates / 'key.pem'}"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            try:
                for backend, host in (("native", "127.0.0.1"), ("c", "127.0.0.1"), ("native", FAR), ("c", FAR)):
                    for _ in range(100):
                        done = subprocess.run([self.place / f"real.{backend}", f"postgres://me:s%C3%A4cret%20%40@{host}:{port}/postgres", "T\u00e9a '; --"], capture_output=True, text=True, timeout=60,
                                              env={**os.environ, "SSL_CERT_FILE": str(self.certificates / "ca.pem")})
                        if "refused" not in done.stdout and "starting up" not in done.stdout:
                            break
                        time.sleep(0.1)
                    self.assertEqual(done.stderr, "")
                    self.assertEqual(done.stdout, f"""1 rows
int {int(host == FAR)} 0 |ssl
1 rows
int 1 0 |id
1 rows
int 1 0 |text 0 0 T\u00e9a '; --|decimal 0 12.34 |int 1 0 |null 0 0 |bytes 0 0 005cff|int -9007199254740993 0 |text 0 0 2026-02-28|id,name,price,sold,note,data,big,at
true true 
false true new row for relation "items" violates check constraint "items_name_check" (23514)
2
error: column "nothing" does not exist (42703)
error: bind message supplies 0 parameters, but prepared statement "" requires 1 (08P01)
[{{"id":1,"name":"T\u00e9a '; --","price":12.34,"sold":true,"note":null}},{{"id":2,"name":"b","price":2.5,"sold":true,"note":"cheap"}},{{"id":3,"name":"b","price":1,"sold":false,"note":"cheap"}}]
20000
COPY from stdin failed: COPY is not supported (57014)
COPY from stdin failed: COPY is not supported (57014)
connection lost: connection is not open

""")
            finally:
                process.terminate()
                process.wait(20)


if __name__ == "__main__":
    unittest.main()
