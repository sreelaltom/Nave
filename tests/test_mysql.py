"""The MySQL library with a server that follows the protocol strictly, and with a real MariaDB when it is installed."""
import base64
import hashlib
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
from tests.test_postgres import ASK, FAR, REAL, root, nave

INSTALL, MARIADB, ADMIN = (shutil.which(name, path=os.environ.get("PATH", "") + ":/usr/sbin:/usr/local/sbin") for name in ("mariadb-install-db", "mariadbd", "mariadb-admin"))
PASSWORD = "p\u00e4ss @:/ that is longer than the 20 bytes of a salt"
ASK = ASK.replace("postgres", "mysql")


def real():
    """The program for PostgreSQL with the SQL of MySQL, and with values of other types."""
    program = REAL.replace("postgres", "mysql")
    for old, new in (("SELECT ssl FROM pg_stat_ssl WHERE pid = pg_backend_pid()", "SELECT VARIABLE_VALUE <> '' AS `ssl` FROM information_schema.SESSION_STATUS WHERE VARIABLE_NAME = 'Ssl_cipher'"),
                     ("id SERIAL PRIMARY KEY, name TEXT NOT", "id INT PRIMARY KEY AUTO_INCREMENT, name VARCHAR(50) NOT"), ("data BYTEA", "data BLOB"),
                     ("VALUES ($1, $2, $3, $4, $5, $6, $7) RETURNING id", "VALUES (?, ?, ?, ?, ?, ?, ?)"), ("VALUES ($1, $2, $3)", "VALUES (?, ?, ?)"),
                     ("name = $1 AND price = $2", "name = ? AND price = ?"), ("SET note = $1 WHERE price < $2", "SET note = ? WHERE price < ?"), ("id = $1", "id = ?"),
                     ("    let copied = mysql.Script(database, \"COPY items FROM STDIN\")", "    let copied = mysql.Script(database, \"SELECT 1; SELECT 2; LOAD DATA LOCAL INFILE '/etc/passwd' INTO TABLE items\")"),
                     ("COPY items FROM STDIN", "COMMIT; COMMIT"), ("SELECT i, repeat('x', 300) AS filler FROM generate_series(1, 20000) AS i", "SELECT seq, repeat('x', 300) AS filler FROM seq_1_to_20000"),
                     ("    let all = ", "    let newest = mysql.LastId(database)\n    let all = "), ("Show(encrypted) + ", "Show(encrypted) + toText(newest) + \"\\n\" + ")):
        if old not in program:
            raise AssertionError(old)
        program = program.replace(old, new)
    return program


def size(number):
    if number < 251:
        return bytes([number])
    for mark, limit, width in ((252, 1 << 16, 2), (253, 1 << 24, 3), (254, 1 << 64, 8)):
        if number < limit:
            return bytes([mark]) + number.to_bytes(width, "little")


def words(content):
    return size(len(content)) + content


def failure(text, code=1064, state=b"#42000"):
    return b"\xff" + struct.pack("<H", code) + state + text.encode()


def done(changed=0, state=2, newest=0):
    return b"\0" + size(changed) + size(newest) + struct.pack("<HH", state, 0)


def end(state=2):
    return b"\xfe" + struct.pack("<HH", 0, state)


def column(name, kind, letters=45, marks=0, places=0):
    return words(b"def") + words(b"shop") + words(b"i") + words(b"items") + words(name.encode()) + words(b"origin") + struct.pack("<BHIBHBH", 12, letters, 9, kind, marks, places, 0)


def rows(columns, *contents, state=2):
    """A result in the binary form. Each row is a list of the bytes of its values, or None."""
    output = [size(len(columns)), *columns, end()]
    for row in contents:
        nulls = sum(1 << place + 2 for place, value in enumerate(row) if value is None)
        output.append(b"\0" + nulls.to_bytes((len(row) + 9) // 8, "little") + b"".join(value for value in row if value is not None))
    return output + [end(state)]


class Server:
    """Answers one client. login says how to log in, and answer gets each statement with its values and gives messages."""
    def __init__(self, login="mysql_native_password", answer=None, password=PASSWORD, encrypt=None, pieces=False, forgets=False, first=None, key=None, host="127.0.0.1", greeting=None):
        self.login, self.answer, self.password, self.encrypt, self.pieces = login, answer, password, encrypt, pieces
        self.forgets, self.first, self.key, self.greeting = forgets, first or login, key, greeting
        self.listener = socket.create_server((host, 0))
        self.port = self.listener.getsockname()[1]
        self.log = []
        self.thread = threading.Thread(target=self.run, daemon=True)
        self.thread.start()

    def finish(self):
        self.thread.join(10)
        if self.thread.is_alive():
            raise AssertionError("the client is still connected")
        return self.log

    def run(self):
        with self.listener:
            self.socket = self.listener.accept()[0]
        self.socket.settimeout(20)
        try:
            self.serve()
        except (ConnectionError, ssl.SSLError, EOFError) as problem:
            self.log.append(type(problem).__name__)
        finally:
            self.socket.close()

    def take(self):
        data = b""
        while len(data) < 4 or len(data) < 4 + int.from_bytes(data[:3], "little"):
            part = self.socket.recv(4 - len(data) if len(data) < 4 else 4 + int.from_bytes(data[:3], "little") - len(data))
            if not part:
                raise EOFError
            data += part
        if data[3] != self.turn:
            self.log.append(f"turn {data[3]}, not {self.turn}")
        self.turn += 1
        return data[4:]

    def put(self, *bodies):
        data = b""
        for body in bodies:
            data += len(body).to_bytes(3, "little") + bytes([self.turn % 256]) + body
            self.turn += 1
        if not self.pieces:
            return self.socket.sendall(data)
        for byte in data:
            self.socket.sendall(bytes([byte]))

    def proof(self, login, salt):
        password = self.password.encode()
        if not password:
            return b""
        if login == "caching_sha2_password":
            once = hashlib.sha256(password).digest()
            other = hashlib.sha256(hashlib.sha256(once).digest() + salt).digest()
        else:
            once = hashlib.sha1(password).digest()
            other = hashlib.sha1(salt + hashlib.sha1(once).digest()).digest()
        return bytes(a ^ b for a, b in zip(once, other))

    def greet(self):
        salt = bytes(range(33, 53))
        abilities = 0x81FFF7FF | (0x800 if self.encrypt else 0)
        self.turn = 0
        if self.greeting is not None:
            self.put(self.greeting)
            return False
        self.put(b"\x0a8.4.0-test\0" + struct.pack("<I", 7) + salt[:8] + b"\0" + struct.pack("<HBHH", abilities & 65535, 45, 2, abilities >> 16) + bytes([21]) + bytes(10) + salt[8:] + b"\0" + self.first.encode() + b"\0")
        answer = self.take()
        if self.encrypt:
            if len(answer) != 32 or not answer[1] & 8:
                self.log.append("no encryption")
                return False
            self.socket = self.encrypt.wrap_socket(self.socket, server_side=True)
            self.log.append("encrypted")
            answer = self.take()
        wanted, largest, letters = struct.unpack("<IIB", answer[:9])
        if wanted & ~abilities or letters != 45 or any(answer[9:32]):
            self.log.append("wrong answer")
        user, rest = answer[32:].split(b"\0", 1)
        proof, rest = rest[1:1 + rest[0]], rest[1 + rest[0]:]
        name, login, rest = rest.split(b"\0")
        if (user, name, rest) != (b"us er", "d\u00e4ta".encode(), b""):
            self.log.append("wrong user or name")
        login = login.decode()
        if login != self.login:
            salt = bytes(range(70, 90))
            self.put(b"\xfe" + self.login.encode() + b"\0" + salt + b"\0")
            proof, login = self.take(), self.login
        if login == "mysql_clear_password":
            accepted = proof == self.password.encode() + b"\0"
        else:
            accepted = proof == self.proof(login, salt)
        if login == "caching_sha2_password" and proof:
            if accepted and not self.forgets:
                self.put(b"\x01\x03")
            else:
                self.put(b"\x01\x04")
                answer = self.take()
                if not self.encrypt:
                    if answer != b"\x02":
                        self.log.append("no question for the key")
                    self.put(b"\x01" + (self.key / "rsa.pem").read_bytes())
                    (self.key / f"sealed{self.port}").write_bytes(self.take())
                    opened = subprocess.run(["openssl", "pkeyutl", "-decrypt", "-inkey", "rsa.key", "-in", f"sealed{self.port}", "-pkeyopt", "rsa_padding_mode:oaep"], capture_output=True, cwd=self.key).stdout
                    answer = bytes(byte ^ salt[place % 20] for place, byte in enumerate(opened))
                accepted = answer == self.password.encode() + b"\0"
        self.put(done() if accepted else failure("Access denied", 1045, b"#28000"))
        return accepted

    def serve(self):
        if not self.greet():
            return
        statements = {}
        while True:
            self.turn = 0
            body = self.take()
            kind, body = body[0], body[1:]
            if kind == 1:
                self.log.append("closed")
                return
            if kind == 22:
                sql = body.decode()
                found = self.answer(sql, None)
                if found[0][:1] == b"\xff":
                    self.put(*found)
                    continue
                statements[len(statements) + 5] = sql
                count = sql.count("?")
                columns = found[0][0] if found[0][0] else 0
                shape = found[1:columns + 2] if columns else []
                self.put(b"\0" + struct.pack("<IHHBH", len(statements) + 4, columns, count, 0, 0), *([column("?", 253)] * count + [end()] if count else []), *shape)
            elif kind == 23:
                number, marks, turns = struct.unpack("<IBI", body[:9])
                if marks or turns != 1:
                    self.log.append("wrong execution")
                self.put(*self.answer(statements[number], self.values(body[9:], statements[number].count("?"))))
            elif kind == 25:
                del statements[struct.unpack("<I", body)[0]]
                self.log.append("freed")
            elif kind == 3:
                self.put(*self.answer(body.decode(), None))
            else:
                self.log.append(f"kind {kind}")

    def values(self, data, count):
        if not count:
            return [] if not data else ["rest"]
        width = (count + 7) // 8
        nulls, data = int.from_bytes(data[:width], "little"), data[width:]
        if data[0] != 1:
            return ["no types"]
        kinds, data = [struct.unpack("<H", data[1 + 2 * i:3 + 2 * i])[0] for i in range(count)], data[1 + 2 * count:]
        values = []
        for place, kind in enumerate(kinds):
            if nulls >> place & 1:
                values.append(None)
            elif kind == 8:
                values.append(struct.unpack("<q", data[:8])[0])
                data = data[8:]
            else:
                length, skip = (data[0], 1) if data[0] < 251 else (int.from_bytes(data[1:data[0] - 249], "little"), data[0] - 249)
                content, data = data[skip:skip + length], data[skip + length:]
                values.append(content if kind == 252 else (kind, content.decode()) if kind != 253 else content.decode())
        return values + (["rest"] if data else [])


@unittest.skipUnless(nave.exists(), "build the compiler with make first")
class MySqlTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        directory = tempfile.TemporaryDirectory()
        cls.addClassCleanup(directory.cleanup)
        cls.place = Path(directory.name)
        (cls.place / "std").symlink_to(root / "std")
        jobs = []
        for name, source in (("ask", ASK), ("real", real())):
            (cls.place / f"{name}.nave").write_text(source)
            for backend in ("native", "c"):
                jobs.append(subprocess.Popen([nave, "build", cls.place / f"{name}.nave", "--backend", backend, "-o", cls.place / f"{name}.{backend}"]))
        cls.certificates = cls.place / "certificates"
        cls.certificates.mkdir()
        make_certificates(cls.certificates)
        (cls.certificates / "names").write_text(f"subjectAltName=IP:{FAR}\n")
        for command in ("x509 -req -in request.pem -CA ca.pem -CAkey ca.key -out two.pem -extfile names -days 2", "genrsa -out rsa.key 2048", "rsa -in rsa.key -pubout -out rsa.pem"):
            subprocess.run(["openssl", *command.split()], check=True, capture_output=True, cwd=cls.certificates)
        for job in jobs:
            if job.wait():
                raise AssertionError(job.args)

    def each(self, test):
        for backend in ("native", "c"):
            with self.subTest(backend=backend):
                test(backend)

    def ask(self, backend, server, sql="? ? ? ? ? ?", value="v", password="p%C3%A4ss%20%40%3A%2F%20that%20is%20longer%20than%20the%2020%20bytes%20of%20a%20salt", host="127.0.0.1", end="", wait=10000, **environment):
        url = f"mysql://us%20er:{password}@{host}:{server.port}/d%C3%A4ta{end}"
        ran = subprocess.run([self.place / f"ask.{backend}", url, sql, value, str(wait)], capture_output=True, text=True, timeout=30, env={**os.environ, **environment})
        self.assertEqual((ran.returncode, ran.stderr), (0, ""))
        return ran.stdout.rstrip("\n").replace(f"{host}:{server.port}", "HOST")

    def test_values(self):
        long = "x" * 300 + "\u20ac'; --"
        columns = [column("id", 8), column("name", 253), column("n" * 300, 246, 63), column("data", 252, 63), column("json", 245, 63), column("none", 3), column("float", 4), column("double", 5), column("text", 254)]
        row = [struct.pack("<q", -5), words(long.encode()), words(b"-0.50"), words(b"\0\xff"), words(b'{"a": 1}'), None, struct.pack("<f", 16777216), struct.pack("<d", 1e22), words(b"\xff")]
        seen = []

        def answer(sql, values):
            seen.append(values)
            # Two results, as a procedure gives.
            return rows(columns, row, row[:5] + [b"\7\0\0\0", struct.pack("<f", -1.5e-10), struct.pack("<d", -5e-324), words(b"")], state=10) + [done(3)]

        def test(backend):
            for pieces in (False, True):
                seen.clear()
                server = Server(answer=answer, pieces=pieces)
                shown = self.ask(backend, server, value=long)
                start = f"int -5 0 |text 0 0 {long}|decimal 0 -0.5 |bytes 0 0 00ff|text 0 0 {{\"a\": 1}}|"
                names = f"|id,name,{'n' * 300},data,json,none,float,double,text\n"
                self.assertEqual(shown, f"2 rows\n{start}null 0 0 |decimal 0 16777216 |decimal 0 1e+22 |bytes 0 0 ff{names}{start}int 7 0 |decimal 0 -1.5e-10 |decimal 0 -5e-324 |text 0 0 {names};0the statement needs 6 values, not 0;true")
                self.assertEqual(server.finish(), ["freed", "freed", "closed"])
                self.assertEqual(seen[1], [long, 5, (246, "0.5"), 1, None, b"\0\xff"])
        self.each(test)

    def test_logins(self):
        def test(backend):
            answer = lambda *_: [done(3)]
            fine, refused = "0 rows\n;0the statement needs 6 values, not 0;true", "HOST: Access denied (1045)"
            for login in ("mysql_native_password", "caching_sha2_password"):
                for first in ("mysql_native_password", "caching_sha2_password", "sha256_password"):
                    server = Server(login, answer, first=first)
                    self.assertEqual(self.ask(backend, server), fine)
                    self.assertEqual(server.finish(), ["freed", "freed", "closed"])
                server = Server(login, answer, password="")
                self.assertEqual(self.ask(backend, server, password=""), fine)
                server = Server(login, answer, password="other", key=self.certificates)
                self.assertEqual(self.ask(backend, server), refused)
                self.assertEqual(server.finish(), [])
            server = Server("caching_sha2_password", answer, forgets=True, key=self.certificates)
            self.assertEqual(self.ask(backend, server), fine)
            self.assertEqual(server.finish(), ["freed", "freed", "closed"])
            # A hostile server may send a key that would take forever to calculate with.
            bad = self.place / f"bad-{backend}"
            bad.mkdir(exist_ok=True)
            body = subprocess.run(["openssl", "rsa", "-in", self.certificates / "rsa.key", "-pubout", "-outform", "DER"], check=True, capture_output=True).stdout
            for wrong in (body[:33] + bytes(256) + body[289:], body[:33] + bytes(255) + b"\1" + body[289:], body[:60], b"", b"\xff" * 300):
                (bad / "rsa.pem").write_text("-----BEGIN PUBLIC KEY-----\n" + base64.b64encode(wrong).decode() + "\n-----END PUBLIC KEY-----\n")
                shown = self.ask(backend, Server("caching_sha2_password", answer, forgets=True, key=bad))
                self.assertEqual(shown, "HOST: the server sent a key that is not supported")
            for login in ("client_ed25519", "mysql_clear_password"):
                self.assertEqual(self.ask(backend, Server(login, answer)), f"HOST: the server asks for a login that is not supported, {login}")
        self.each(test)

    def test_failures(self):
        def test(backend):
            self.assertEqual(self.ask(backend, Server(greeting=failure("Too many connections", 1040, b""))), "HOST: Too many connections (1040)")
            self.assertEqual(self.ask(backend, Server(greeting=b"HTTP/1.1 400 Bad Request")), "HOST: the server does not answer as MySQL does")
            self.assertEqual(self.ask(backend, Server(greeting=b"\x0a8\0")), "HOST: the server does not answer as MySQL does")
            self.assertEqual(self.ask(backend, Server(answer=lambda *_: [failure("no such table")])), "error: no such table (1064)\nno such table (1064);0no such table (1064);true")
            bad = rows([column("id", 3)], [b"\1\0\0\0"])[:-1] + [failure("stopped", 1317)]
            self.assertEqual(self.ask(backend, Server(answer=lambda *_: bad)), "error: stopped (1317)\nstopped (1317);0the statement needs 6 values, not 0;true")
            lost = "error: connection lost: {0}\nconnection lost: connection is not open;0connection lost: connection is not open;false"
            # A server may not ask for a file of this computer.
            self.assertEqual(self.ask(backend, Server(answer=lambda _, values: [done()] if values is None else [b"\xfb/etc/passwd"])), lost.format("the server does not answer as MySQL does"))
            self.assertEqual(self.ask(backend, Server(answer=lambda _, values: [done()] if values is None else rows([column("id", 3)], [b""])[:-1]), wait=300), lost.format("timed out"))

            def leave(_, values):
                if values is not None:
                    raise EOFError
                return [done()]
            self.assertEqual(self.ask(backend, Server(answer=leave)).replace("Connection reset by peer", "connection closed"), lost.format("connection closed"))
        self.each(test)

    def test_addresses(self):
        def test(backend):
            for address, problem in (("postgres://a@b/c", "the address is not like mysql://user:password@host:3306/name"), ("mysql://a@b", "the address is not like mysql://user:password@host:3306/name"),
                                     ("mysql://b/c", "the address must have one @"), ("mysql://a@b/c?x=1", "unknown option x"), ("mariadb://a@127.0.0.1:1/c", "127.0.0.1:1: Connection refused")):
                ran = subprocess.run([self.place / f"ask.{backend}", address, "x", "v", "1000"], capture_output=True, text=True, timeout=30)
                self.assertTrue(ran.stdout.startswith(problem), ran.stdout)
        self.each(test)

    def test_encryption(self):
        """Another computer is only reached with encryption."""
        def test(backend):
            answer = lambda *_: [done(3)]
            fine = "0 rows\n;0the statement needs 6 values, not 0;true"
            trust = {"SSL_CERT_FILE": str(self.certificates / "ca.pem")}
            for name in ("two", "unknown"):
                context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
                context.load_cert_chain(self.certificates / f"{name}.pem", self.certificates / "key.pem")
                for login in ("mysql_native_password", "caching_sha2_password", "mysql_clear_password"):
                    server = Server(login, answer, encrypt=context, forgets=True, host=FAR)
                    shown = self.ask(backend, server, host=FAR, **trust)
                    if name == "two":
                        self.assertEqual(shown, fine)
                        self.assertEqual(server.finish(), ["encrypted", "freed", "freed", "closed"])
                    else:
                        self.assertTrue(shown.startswith("HOST: the certificate was refused: "), shown)
            context.load_cert_chain(self.certificates / "good.pem", self.certificates / "key.pem")
            server = Server(answer=answer, encrypt=context)
            self.assertEqual(self.ask(backend, server, end="?sslmode=require", **trust), fine)
            self.assertEqual(server.finish()[0], "encrypted")
            self.assertEqual(self.ask(backend, Server(host=FAR), host=FAR), "HOST: the server offers no encryption. End the address with ?sslmode=disable to connect without it")
            self.assertEqual(self.ask(backend, Server(answer=answer, host=FAR), host=FAR, end="?sslmode=disable"), fine)
            server = Server("caching_sha2_password", answer, forgets=True, key=self.certificates, host=FAR)
            self.assertEqual(self.ask(backend, server, host=FAR, end="?sslmode=disable"), "HOST: the server asks for the password over a connection without encryption")
        self.each(test)

    @unittest.skipUnless(INSTALL and MARIADB and ADMIN and os.getuid(), "needs the MariaDB server")
    def test_real_server(self):
        data = self.place / "data"
        start = self.place / "start.sql"
        start.write_text("CREATE DATABASE shop CHARACTER SET utf8mb4;\nCREATE USER me@'%' IDENTIFIED BY 's\u00e4cret @';\nGRANT ALL ON shop.* TO me@'%';\n")
        subprocess.run([INSTALL, "--no-defaults", f"--datadir={data}", "--auth-root-authentication-method=normal", "--skip-test-db"], check=True, capture_output=True)
        with socket.create_server(("127.0.0.1", 0)) as free:
            port = free.getsockname()[1]
        process = subprocess.Popen([MARIADB, "--no-defaults", f"--datadir={data}", f"--port={port}", f"--socket={self.place / 'socket'}", "--bind-address=0.0.0.0", "--skip-name-resolve", f"--init-file={start}",
                                    f"--ssl-cert={self.certificates / 'two.pem'}", f"--ssl-key={self.certificates / 'key.pem'}"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            for backend, host in (("native", "127.0.0.1"), ("c", "127.0.0.1"), ("native", FAR), ("c", FAR)):
                for _ in range(100):
                    ran = subprocess.run([self.place / f"real.{backend}", f"mysql://me:s%C3%A4cret%20%40@{host}:{port}/shop", "T\u00e9a '; --"], capture_output=True, text=True, timeout=60,
                                         env={**os.environ, "SSL_CERT_FILE": str(self.certificates / "ca.pem")})
                    if "refused" not in ran.stdout:
                        break
                    time.sleep(0.1)
                self.assertEqual(ran.stderr, "")
                self.assertEqual(ran.stdout, f"""1 rows
int {int(host == FAR)} 0 |ssl
1
0 rows
1 rows
int 1 0 |text 0 0 T\u00e9a '; --|decimal 0 12.34 |int 1 0 |null 0 0 |bytes 0 0 005cff|int -9007199254740993 0 |text 0 0 2026-02-28|id,name,price,sold,note,data,big,at
true true 
false true CONSTRAINT `items.name` failed for `shop`.`items` (4025)
2
error: Unknown column 'nothing' in 'SELECT' (1054)
error: the statement needs 1 values, not 0
[{{"id":1,"name":"T\u00e9a '; --","price":12.34,"sold":true,"note":null}},{{"id":2,"name":"b","price":2.5,"sold":true,"note":"cheap"}},{{"id":3,"name":"b","price":1,"sold":false,"note":"cheap"}}]
20000
The used command is not allowed because the MariaDB server or client has disabled the local infile capability (4166)
You have an error in your SQL syntax; check the manual that corresponds to your MariaDB server version for the right syntax to use near 'COMMIT' at line 1 (1064)
connection lost: connection is not open

""")
        finally:
            # The security profile of some systems refuses signals to this server.
            subprocess.run([ADMIN, "--no-defaults", "-h127.0.0.1", f"-P{port}", "-uroot", "shutdown"], check=True, capture_output=True)
            process.wait(30)


if __name__ == "__main__":
    unittest.main()
