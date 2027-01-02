"""Sockets, the HTTP library and the example backend with real, slow and hostile clients, on both backends."""
import concurrent.futures
import contextlib
import http.client
import json
import os
from pathlib import Path
import random
import shutil
import signal
import socket
import sqlite3
import ssl
import subprocess
import tempfile
import threading
import time
import unittest

root = Path(__file__).resolve().parents[1]
nave = root / "build/nave"

ECHO = """
import "std/core.nave" as core
import "std/http.nave" as http
import "std/io.nave" as io
import "std/url.nave" as url

unit Route
    request: http.Request
    served: Int
    out http.Response
    if request.path == "/count"
        => http.Reply(200, toText(served))
    else if request.path == "/query"
        => http.Reply(200, core.OrText(http.QueryOf(request, "q"), "none") + "|" + request.query)
    else if request.path == "/inject"
        => http.WithHeader(http.Reply(200, "x"), "X-A", "1\\r\\nX-B: 2")
    else if request.path == "/inject-name"
        => http.WithHeader(http.Reply(200, "x"), "X-A: 1\\r\\nX-B", "2")
    else if request.path == "/status"
        => http.Response(99, List[http.Header](), "")
    else if request.path == "/stale"
        => http.Reply(412, "[" + core.OrText(http.HeaderOf(request.headers, "If-Match"), "none") + "]")
    else if request.path == "/managed"
        => http.WithHeader(http.WithHeader(http.Reply(200, "xy"), "content-length", "9"), "X-Ok", "a \\"b\\"\\tc")
    else if request.path == "/empty"
        => http.Response(204, List[http.Header](), "ignored")
    end
    var lines = [request.method, joinText(url.Segments(request.path), "|"), "?" + request.query]
    for header in request.headers
        set lines = append(lines, header.name + "=" + header.value)
    end
    => http.Reply(200, joinText(lines, "\\n") + "\\n\\n" + request.body)
end

unit Serve
    server: http.Server
    served: Int
    uses network
    out Text
    let request = http.Next(server)
    if not request.ok
        => request.error
    else if request.value.path == "/stop"
        do http.Respond(request.value, http.Reply(200, "bye"))
        => "served " + toText(served) + " " + toText(http.Close(server))
    end
    do http.Respond(request.value, Route(request.value, served))
    => Serve(server, served + 1)
end

unit Main
    limit: Int
    uses console, network
    out Text
    let server = http.Listen("127.0.0.1", 0)
    do io.WriteLine(toText(server.value.port))
    => Serve(http.Server(server.value, limit: limit), 0)
end
"""

# The same server with HTTPS.
SAFE = ECHO[:ECHO.index("unit Main")].replace('import "std/http.nave"', 'import "std/fs.nave" as fs\nimport "std/http.nave"') + """
unit Main
    certificate: Text
    key: Text
    limit: Int
    uses console, files, network
    out Text
    let first = fs.Read(certificate)
    let second = fs.Read(key)
    let server = http.ListenSecure("127.0.0.1", 0, first.value, second.value)
    if not server.ok
        => "error: 0\\n" + server.error
    end
    do io.WriteLine(toText(server.value.port))
    => Serve(http.Server(server.value, limit: limit), 0)
end
"""

# /slow waits, /fail stops the worker, /end stops the server. The others give how often this worker answered.
WORKERS = """
import "std/core.nave" as core
import "std/fs.nave" as fs
import "std/http.nave" as http
import "std/io.nave" as io
import "std/sqlite.nave" as sqlite
import "std/time.nave" as time

unit Route
    request: http.Request
    count: Int
    uses clock
    out http.Response
    if request.path == "/slow"
        do time.Sleep(500)
    else if request.path == "/fail"
        => http.Reply(200, toText(1 / (count - count)))
    end
    => http.Reply(200, toText(count))
end

unit Serve
    server: http.Server
    count: Int
    uses network, clock
    out Text
    let request = try http.Next(server) else error
    let response = Route(request, count)
    do http.Respond(request, response)
    if request.path == "/end"
        => "ended"
    end
    => Serve(server, count + 1)
end

unit Listen
    place: Text
    uses files, network
    out http.ResultServer
    if place == ""
        => http.Listen("127.0.0.1", 0)
    end
    let certificate = try fs.Read(place + "/good.pem")
    let key = try fs.Read(place + "/key.pem")
    => http.ListenSecure("127.0.0.1", 0, certificate, key)
end

unit Refused
    server: http.Server
    uses files, network
    out Text
    let database = try sqlite.Open(":memory:") else error
    let early = http.Workers(server, 2)
    do sqlite.Close(database)
    let many = http.Workers(server, 257)
    let none = http.Workers(http.Server(server, id: 5), 2)
    => early.error + ";" + many.error + ";" + none.error
end

unit Main
    workers: Int
    place: Text
    mode: Text
    uses files, network, console, clock
    out Text
    let server = try Listen(place) else error
    if mode == "refused"
        => Refused(server)
    end
    do io.WriteLine(toText(server.port))
    do try http.Workers(server, workers) else error
    let again = http.Workers(server, workers)
    if again.ok or mode == "stop"
        => "stopped: " + again.error
    else if mode == "crash"
        => toText(1 / (server.limit - server.limit))
    end
    => Serve(server, 0)
end
"""

FETCH = """
import "std/http.nave" as http

unit Main
    method: Text
    url: Text
    body: Text
    timeout: Int
    uses network
    out Text
    let made = http.Call(http.NewCall(method, url), body: body, timeout: timeout, limit: 1000)
    let answer = http.Send(made)
    if not answer.ok
        => "error: " + answer.error
    end
    var lines = [toText(answer.value.status)]
    for header in answer.value.headers
        set lines = append(lines, header.name + "=" + header.value)
    end
    => joinText(lines, ";") + "|" + answer.value.body
end
"""

# Answers each line with the line and an exclamation mark, and the line "bytes" with the bytes after it.
LINES = """
import "std/io.nave" as io
import "std/net.nave" as net

unit Talk
    connection: net.Connection
    uses network
    out Text
    let line = net.ReceiveLine(connection)
    if not line.ok
        => line.error
    else if line.value == "bytes"
        let bytes = net.ReceiveBytes(connection)
        let echoed = net.SendBytes(connection, bytes.value)
        => Talk(connection)
    else if line.value == "text"
        let text = net.Receive(connection)
        if not text.ok
            => "text: " + text.error
        end
        let again = net.Send(connection, toText(size(text.value)) + text.value)
        => Talk(connection)
    end
    let sent = net.Send(connection, line.value + "!\\n")
    if not sent.ok
        => sent.error
    end
    => Talk(connection)
end

unit Main
    rounds: Int
    timeout: Int
    uses console, network
    out Text
    let listener = net.Listen("127.0.0.1", 0)
    do io.WriteLine(toText(listener.value.port))
    let refused = net.Listen("127.0.0.1", listener.value.port)
    do io.WriteLine(refused.error)
    let early = net.Accept(listener.value, 20)
    do io.WriteLine(early.error)
    => Rounds(listener.value, rounds, timeout)
end

unit Rounds
    listener: net.Listener
    rounds: Int
    timeout: Int
    uses console, network
    out Text
    if rounds == 0
        let stopped = net.StopListening(listener)
        let again = net.StopListening(listener)
        => "done " + toText(stopped) + " " + toText(again)
    end
    let client = net.Accept(listener, 10000)
    let peer = net.Peer(client.value)
    do io.WriteLine(peer)
    let talked = Talk(net.Connection(client.value, timeout: timeout))
    do io.WriteLine(talked)
    let closed = net.Close(client.value)
    let again = net.Close(client.value)
    do io.WriteLine(toText(closed) + " " + toText(again))
    let late = net.Send(client.value, "x")
    do io.WriteLine(late.error)
    => Rounds(listener, rounds - 1, timeout)
end
"""

BUILD = Path()
CERTIFICATES = Path()


def setUpModule():
    """Build every program once with each backend."""
    global BUILD, CERTIFICATES
    directory = tempfile.TemporaryDirectory()
    unittest.addModuleCleanup(directory.cleanup)
    BUILD = Path(directory.name)
    (BUILD / "std").symlink_to(root / "std")
    if shutil.which("openssl"):
        CERTIFICATES = BUILD / "certificates"
        CERTIFICATES.mkdir()
        make_certificates(CERTIFICATES)
    sources = {"echo": ECHO, "safe": SAFE, "workers": WORKERS, "fetch": FETCH, "lines": LINES, "tls": TLS}
    jobs = []
    for name, source in sources.items():
        (BUILD / f"{name}.nave").write_text(source)
    sources["backend"] = None
    for name in sources:
        path = root / "examples/backend/main.nave" if name == "backend" else BUILD / f"{name}.nave"
        for backend in ("native", "c"):
            jobs.append(subprocess.Popen([nave, "build", path, "--backend", backend, "-o", BUILD / f"{name}.{backend}"]))
    for job in jobs:
        if job.wait():
            raise AssertionError(job.args)


def make_certificates(place):
    """An authority that only these tests trust, another one, and certificates from both for one key."""
    def openssl(*arguments):
        subprocess.run(["openssl", *map(str, arguments)], check=True, capture_output=True, cwd=place)
    for name in ("ca", "other"):
        openssl("req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1", "-nodes", "-days", 2, "-subj", f"/CN={name}",
                "-keyout", f"{name}.key", "-out", f"{name}.pem")
    openssl("req", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1", "-nodes", "-subj", "/CN=localhost", "-keyout", "key.pem", "-out", "request.pem")
    for name, authority, names, days in (("good", "ca", "DNS:localhost,IP:127.0.0.1", ["-days", 2]), ("unknown", "other", "DNS:localhost", ["-days", 2]),
                                         ("name", "ca", "DNS:a.localhost,DNS:*.example.com", ["-days", 2]),
                                         ("old", "ca", "DNS:localhost", ["-not_before", "20200101000000Z", "-not_after", "20200201000000Z"])):
        (place / "names").write_text(f"subjectAltName={names}\n")
        openssl("x509", "-req", "-in", "request.pem", "-CA", f"{authority}.pem", "-CAkey", f"{authority}.key", "-out", f"{name}.pem", "-extfile", "names", *days)


def trust():
    """Settings of a client that trusts the test authority."""
    context = ssl.create_default_context(cafile=CERTIFICATES / "ca.pem")
    context.verify_flags &= ~ssl.VERIFY_X509_STRICT  # The authority states no uses.
    return context


class Running:
    """A Nave server process. The first line it prints ends with its port."""
    def __init__(self, name, backend, *arguments, **environment):
        self.secure = None
        if name == "safe":
            arguments = [CERTIFICATES / "good.pem", CERTIFICATES / "key.pem", *arguments]
            self.secure = trust()
        self.process = subprocess.Popen([BUILD / f"{name}.{backend}", *map(str, arguments)], stdout=subprocess.PIPE,
                                        stderr=subprocess.PIPE, text=True, env={**os.environ, **environment})
        self.port = int(self.process.stdout.readline().strip().split(":")[-1])

    def connect(self, timeout=10):
        plain = socket.create_connection(("127.0.0.1", self.port), timeout)
        return self.secure.wrap_socket(plain, server_hostname="localhost", suppress_ragged_eofs=False) if self.secure else plain

    def client(self, timeout):
        if self.secure:
            return http.client.HTTPSConnection("localhost", self.port, timeout=timeout, context=self.secure)
        return http.client.HTTPConnection("127.0.0.1", self.port, timeout=timeout)

    def ask(self, data):
        """Send bytes, and read until the server closes."""
        with self.connect() as client:
            client.sendall(data)
            return read_all(client)

    def finish(self):
        """What the process prints to the end."""
        out, error = self.process.communicate(timeout=20)
        return self.process.returncode, out, error

    def __enter__(self):
        return self

    def __exit__(self, *_):
        if self.process.poll() is None:
            self.process.kill()
        self.process.communicate()


def read_all(client):
    data = b""
    while part := client.recv(65536):
        data += part
    return data


def read_response(stream, bodiless=False):
    status = stream.readline()
    headers = {}
    while (line := stream.readline()) not in (b"\r\n", b""):
        name, value = line.decode().split(":", 1)
        headers[name.lower()] = value.strip()
    return status.decode().strip(), headers, b"" if bodiless else stream.read(int(headers.get("content-length", 0)))


def both(test):
    def run(self):
        for backend in ("native", "c"):
            with self.subTest(backend=backend):
                test(self, backend)
    return run


LAST = b"Host: x\r\nConnection: close\r\n\r\n"


@unittest.skipUnless(nave.exists(), "build the compiler with make first")
class ServerTests(unittest.TestCase):
    program = "echo"

    @both
    def test_connection_reuse_and_answers(self, backend):
        with Running(self.program, backend, 100000) as server:
            client = server.client(10)
            for i in range(50):
                client.request("PUT", f"/a%20b/{i}//?x=1?2&y", "caf\u00e9 \U0001f600".encode() * i, {"X-Long": "v:" * i})
                answer = client.getresponse()
                head, body = answer.read().decode().split("\n\n", 1)
                lines = head.split("\n")
                self.assertEqual(lines[:3], ["PUT", f"a b|{i}||", "?x=1?2&y"])
                self.assertIn("x-long=" + "v:" * i, lines)
                self.assertEqual(body, "caf\u00e9 \U0001f600" * i)
                self.assertEqual(answer.status, 200)
            self.assertEqual(client.sock.getpeername()[1], server.port)
            for path, status, body in (("/query?q=a+b%C3%A9&q=2", 200, "a b\u00e9|q=a+b%C3%A9&q=2"), ("/query", 200, "none|"),
                                       ("/inject", 500, ""), ("/inject-name", 500, ""), ("/status", 500, ""), ("/count", 200, "55")):
                client.request("GET", path)
                answer = client.getresponse()
                self.assertEqual((answer.status, answer.read().decode(), answer.headers.get("X-B")), (status, body, None), path)
            client.request("GET", "/managed")
            answer = client.getresponse()
            self.assertEqual((answer.read(), answer.headers["X-Ok"]), (b"xy", 'a "b"\tc'))
            client.request("HEAD", "/count")
            answer = client.getresponse()
            self.assertEqual((answer.read(), answer.headers["Content-Length"]), (b"", "2"))
            client.request("GET", "/empty")
            answer = client.getresponse()
            self.assertEqual((answer.status, answer.read(), answer.headers["Content-Length"]), (204, b"", None))
            client.request("GET", "/stop")
            self.assertEqual(client.getresponse().read(), b"bye")
            self.assertEqual(server.finish(), (0, "served 59 true\n", ""))

    @both
    def test_old_and_closing_clients(self, backend):
        with Running(self.program, backend, 1000) as server:
            self.assertIn(b"Connection: close\r\n", server.ask(b"GET /count HTTP/1.0\r\n\r\n"))
            self.assertIn(b"Connection: close\r\n", server.ask(b"GET /count HTTP/1.1\r\nHOST:x\r\nconnection: foo , CLOSE\r\n\r\n"))
            with server.connect() as client:
                stream = client.makefile("rb")
                for _ in range(3):
                    client.sendall(b"GET /count HTTP/1.0\r\nConnection: Keep-Alive\r\n\r\n")
                    self.assertEqual(read_response(stream)[1]["connection"], "keep-alive")
            # The whole address of a request for a proxy is accepted.
            self.assertTrue(server.ask(b"GET http://a.example/x/y?z HTTP/1.1\r\n" + LAST).split(b"\r\n\r\n")[1].startswith(b"GET\nx|y\n?z\n"))

    @both
    def test_split_and_pipelined(self, backend):
        """Requests that arrive in random pieces and several at once are answered in order."""
        draw = random.Random(3)
        with Running(self.program, backend, 100000) as server:
            for _ in range(60):
                expected, data = [], b""
                for i in range(draw.randint(1, 6)):
                    body = bytes(draw.choice(b"abc\r\n0;:") for _ in range(draw.choice((0, 1, 7, 300))))
                    data += b"\r\n" * draw.randint(0, 1) + b"POST /%d HTTP/1.1\r\nHost: x\r\n" % i
                    if draw.random() < 0.5:
                        data += b"Transfer-Encoding: Chunked\r\n\r\n"
                        at = 0
                        while at < len(body):
                            count = draw.randint(1, len(body) - at)
                            data += b"%s%x%s\r\n%s\r\n" % (draw.choice((b"", b"00")), count, draw.choice((b"", b";a=b")), body[at:at+count])
                            at += count
                        data += b"0\r\n" + draw.choice((b"", b"X-Sum: 1\r\n")) + b"\r\n"
                    else:
                        data += b"Content-Length: %d\r\n\r\n%s" % (len(body), body)
                    expected.append((b"/%d" % i, body))
                with server.connect() as client:
                    client.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                    at = 0
                    while at < len(data):
                        count = draw.choice((1, 2, 5, 50, 1000))
                        client.sendall(data[at:at+count])
                        at += count
                    stream = client.makefile("rb")
                    for path, body in expected:
                        status, _, answer = read_response(stream)
                        head, seen = answer.split(b"\n\n", 1)
                        self.assertEqual((status, head.split(b"\n")[1], seen), ("HTTP/1.1 200 OK", path[1:], body))

    @both
    def test_precondition(self, backend):
        """Header values arrive without surrounding spaces, and 412 has its own reason text."""
        with Running(self.program, backend, 1000) as server:
            with server.connect() as client:
                client.sendall(b'GET /stale HTTP/1.1\r\nHost: x\r\nIf-Match: \t "1 2"  \r\n\r\n')
                status, _, body = read_response(client.makefile("rb"))
                self.assertEqual((status, body), ("HTTP/1.1 412 Precondition Failed", b'["1 2"]'))

    @both
    def test_invalid_requests(self, backend):
        """Messages that two programs could read differently are refused and the connection is closed."""
        get = b"GET / HTTP/1.1\r\nHost: x\r\n"
        post = b"POST / HTTP/1.1\r\nHost: x\r\n"
        chunked = post + b"Transfer-Encoding: chunked\r\n\r\n"
        cases = [
            (400, b"GET / HTTP/1.1\r\n\r\n"), (400, get + b"Host: y\r\n\r\n"), (400, b"GET /\r\n\r\n"), (400, b"\x16\x03\x01\x02\x00\x01\n\n"),
            (400, b"GET  / HTTP/1.1\r\nHost: x\r\n\r\n"), (400, b"GET / HTTP/1.1 \r\nHost: x\r\n\r\n"), (400, b"GET / http/1.1\r\nHost: x\r\n\r\n"),
            (400, b"G\x01T / HTTP/1.1\r\nHost: x\r\n\r\n"), (400, b"GET /a\tb HTTP/1.1\r\nHost: x\r\n\r\n"), (505, b"GET / HTTP/2.0\r\nHost: x\r\n\r\n"),
            (400, b"GET / HTTP/1.1\nHost: x\n\n"), (400, get + b"A: b\nC: d\r\n\r\n"), (400, get + b"A: b\rC: d\r\n\r\n"),
            (400, get + b"A : b\r\n\r\n"), (400, get + b" folded\r\n\r\n"), (400, get + b"A: b\r\n c\r\n\r\n"), (400, get + b"no colon\r\n\r\n"),
            (400, get + b": b\r\n\r\n"), (400, get + b"A: \x00\r\n\r\n"), (400, get + b"A: \xff\r\n\r\n"), (400, get + b"A: \x7f\r\n\r\n"),
            (400, post + b"Content-Length: 1\r\nContent-Length: 1\r\n\r\na"), (400, post + b"Content-Length: +1\r\n\r\na"),
            (400, post + b"Content-Length: -1\r\n\r\na"), (400, post + b"Content-Length: 1, 1\r\n\r\na"), (400, post + b"Content-Length: 0x1\r\n\r\na"),
            (400, post + b"Content-Length:\r\n\r\n"), (400, post + b"Content-Length: 99999999999999999999\r\n\r\n"),
            (400, post + b"Content-Length: 1\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n"),
            (400, post + b"Transfer-Encoding: chunked\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n"),
            (400, b"POST / HTTP/1.0\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n"),
            (501, post + b"Transfer-Encoding: gzip, chunked\r\n\r\n"), (501, post + b"Transfer-Encoding: xchunked\r\n\r\n"),
            (417, post + b"Expect: miracles\r\n\r\n"), (413, post + b"Content-Length: 1001\r\n\r\n"),
            (413, chunked + b"3e9\r\n"), (413, chunked + b"1f4\r\n" + b"a" * 500 + b"\r\n1f5\r\n"), (413, chunked + b"fffffffffffffff\r\n"),
            (400, chunked + b"ffffffffffffffffffff\r\n"), (400, chunked + b"x\r\n"), (400, chunked + b"\r\n"), (400, chunked + b"1\na\r\n"),
            (400, chunked + b"1\r\nab\r\n"), (400, chunked + b"1 \r\na\r\n"), (400, chunked + b"-1\r\na\r\n"), (400, chunked + b"0\r\nA: b\n\r\n"),
            (400, chunked + b"1;" + b"e" * 2000), (431, chunked + b"0\r\n" + b"A: b\r\n" * 2000), (400, chunked + b"1\r\n\xc3\r\n0\r\n\r\n"),
            (400, post + b"Content-Length: 2\r\n\r\n\xc3\x28"), (400, post + b"Content-Length: 1\r\n\r\n\x00"),
            (431, get + b"A: " + b"b" * 40000 + b"\r\n\r\n"), (431, b"GET /" + b"a" * 100000),
        ]
        with Running(self.program, backend, 1000) as server:
            for status, data in cases:
                answer = server.ask(data)
                self.assertEqual(answer[:12], b"HTTP/1.1 %d" % status, data[:200])
                self.assertEqual(answer.count(b"HTTP/1.1 "), 1, data[:200])
                self.assertIn(b"Connection: close\r\n", answer)
            # A valid request before an invalid one is answered.
            answer = server.ask(get + b"\r\n" + b"GET\r\n\r\n" + get + b"\r\n")
            self.assertEqual([part[:3] for part in answer.split(b"HTTP/1.1 ")[1:]], [b"200", b"400"])
            self.assertIn(b"\r\n\r\n1", server.ask(b"GET /count HTTP/1.1\r\n" + LAST))

    @both
    def test_random_damage(self, backend):
        """Changed bytes give an answer or a closed connection, and the server goes on."""
        draw = random.Random(5)
        base = b"POST /a?b HTTP/1.1\r\nHost: x\r\nTransfer-Encoding: chunked\r\nA: b\r\n\r\n3\r\nabc\r\n0\r\n\r\n"
        with Running(self.program, backend, 1000) as server:
            for _ in range(500):
                data = bytearray(base)
                for _ in range(draw.randint(1, 3)):
                    at = draw.randrange(len(data))
                    data[at:at+draw.randint(0, 2)] = bytes(draw.choice(b"\x00\r\n: 0aZ;\xff\xc3\x80") for _ in range(draw.randint(0, 2)))
                with server.connect() as client:
                    client.sendall(data)
                    socket.socket.shutdown(client, socket.SHUT_WR)  # That of ssl would end the encryption.
                    answer = read_all(client)
                self.assertTrue(answer == b"" or answer.startswith(b"HTTP/1.1 "), data)
            self.assertIn(b" 200 ", server.ask(b"GET /count HTTP/1.1\r\n" + LAST))
            self.assertIsNone(server.process.poll())

    @both
    def test_expect_continue(self, backend):
        with Running(self.program, backend, 1000) as server, server.connect() as client:
            stream = client.makefile("rb")
            client.sendall(b"POST / HTTP/1.1\r\nHost: x\r\nContent-Length: 3\r\nExpect: 100-Continue\r\n\r\n")
            self.assertEqual(stream.readline() + stream.readline(), b"HTTP/1.1 100 Continue\r\n\r\n")
            client.sendall(b"abc")
            self.assertTrue(read_response(stream)[2].endswith(b"\n\nabc"))
            client.sendall(b"POST / HTTP/1.1\r\nHost: x\r\nContent-Length: 3000\r\nExpect: 100-continue\r\n\r\n")
            self.assertEqual(stream.readline()[:12], b"HTTP/1.1 413")

    @both
    def test_slow_clients_do_not_block(self, backend):
        """Silent, unfinished and unread connections leave the others served."""
        body = b"z" * 8_000_000
        with Running(self.program, backend, 10_000_000) as server:
            held = [server.connect() for _ in range(200)]
            for i, client in enumerate(held):
                if i % 2:
                    client.sendall(b"POST / HTTP/1.1\r\nHost: x\r\nContent-Length: 10\r\n\r\nabc")
            reader = server.connect(30)
            reader.sendall(b"POST / HTTP/1.1\r\nConnection: close\r\nHost: x\r\nContent-Length: %d\r\n\r\n" % len(body) + body)
            start = time.monotonic()
            for _ in range(100):
                self.assertIn(b" 200 ", server.ask(b"GET /count HTTP/1.1\r\n" + LAST))
            self.assertLess(time.monotonic() - start, 5)
            self.assertTrue(read_all(reader).endswith(b"\n\n" + body))
            held[1].sendall(b"defghij")
            self.assertTrue(read_response(held[1].makefile("rb"))[2].endswith(b"\n\nabcdefghij"))
            for client in held + [reader]:
                client.close()

    @both
    def test_more_clients_than_places(self, backend):
        """Idle connections make room for new ones."""
        with Running(self.program, backend, 1000) as server:
            held = []
            try:
                for _ in range(900):
                    held.append(server.connect())
            except OSError:
                self.skipTest("the system allows too few open files")
            for _ in range(3):
                for client in held[:300]:
                    client.close()
                held = held[300:] + [server.connect() for _ in range(300)]
            extra = [server.connect() for _ in range(100)]
            secure = f"""
import ssl
context = ssl.create_default_context(cafile={str(CERTIFICATES / "ca.pem")!r})
context.verify_flags &= ~ssl.VERIFY_X509_STRICT
held[-1] = context.wrap_socket(held[-1], server_hostname="localhost")
""" if server.secure else ""
            others = subprocess.Popen(["python3", "-c", f"""
import socket
held = [socket.create_connection(("127.0.0.1", {server.port})) for _ in range(200)]
{secure}
held[-1].sendall(b"GET /count HTTP/1.1\\r\\nHost: x\\r\\n\\r\\n")
print(held[-1].recv(100)[:12].decode())
"""], stdout=subprocess.PIPE, text=True)
            self.assertEqual(others.communicate(timeout=20)[0], "HTTP/1.1 200\n")
            for client in held + extra:
                client.close()
            self.assertIn(b" 200 ", server.ask(b"GET /count HTTP/1.1\r\n" + LAST))

    @both
    def test_clients_that_leave(self, backend):
        with Running(self.program, backend, 10_000_000) as server:
            for i in range(200):
                client = server.connect()
                client.sendall(b"POST / HTTP/1.1\r\nHost: x\r\nContent-Length: 300000\r\n\r\n" + b"a" * (300000 if i % 2 else 5))
                if i % 4 == 1:
                    client.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, b"\1\0\0\0\0\0\0\0")
                client.close()
            self.assertIn(b" 200 ", server.ask(b"GET /count HTTP/1.1\r\n" + LAST))

    @both
    def test_collection_under_stress(self, backend):
        """Values stay whole when freed memory is overwritten at once."""
        with Running(self.program, backend, 100000, NAVE_GC_STRESS="3") as server:
            client = server.client(20)
            for i in range(20):
                client.request("POST", f"/p{i}/caf%C3%A9?q={i}", f"body {i} " * 20)
                answer = client.getresponse().read().decode()
                self.assertTrue(answer.startswith(f"POST\np{i}|caf\u00e9\n?q={i}\n"), answer)
                self.assertTrue(answer.endswith("\n\n" + f"body {i} " * 20))


@unittest.skipUnless(shutil.which("openssl"), "needs the openssl command for certificates")
class SecureServerTests(ServerTests):
    """Everything that holds for HTTP also holds for HTTPS."""
    program = "safe"

    @both
    def test_versions_and_trust(self, backend):
        with Running("safe", backend, 1000) as server:
            for version in (ssl.TLSVersion.TLSv1_2, ssl.TLSVersion.TLSv1_3):
                server.secure.minimum_version = server.secure.maximum_version = version
                with server.connect() as client:
                    self.assertEqual(client.version(), version.name.replace("_", "."))
                    client.sendall(b"GET /count HTTP/1.1\r\nHost: x\r\n\r\n")
                    self.assertEqual(read_response(client.makefile("rb"))[0], "HTTP/1.1 200 OK")
            server.secure = ssl.create_default_context()
            with self.assertRaises(ssl.SSLCertVerificationError):
                server.connect()
            old = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
            old.check_hostname, old.verify_mode = False, ssl.CERT_NONE
            old.set_ciphers("ALL:@SECLEVEL=0")
            old.minimum_version, old.maximum_version = ssl.TLSVersion.TLSv1, ssl.TLSVersion.TLSv1_1
            server.secure = old
            with self.assertRaises(OSError):
                server.connect()

    @both
    def test_clients_without_encryption(self, backend):
        """Silent clients, plain HTTP and damaged handshakes end alone."""
        with Running("safe", backend, 1000) as server:
            plain = [socket.create_connection(("127.0.0.1", server.port), 10) for _ in range(300)]
            chance = random.Random(7)
            for i, client in enumerate(plain):
                if i % 3 == 1:
                    client.sendall(b"GET /count HTTP/1.1\r\nHost: x\r\n\r\n")
                elif i % 3 == 2:
                    client.sendall(b"\x16\x03\x01\x02\x00\x01\x00\x01\xfc\x03\x03" + chance.randbytes(chance.randrange(600)))
            start = time.monotonic()
            for _ in range(20):
                self.assertIn(b" 200 ", server.ask(b"GET /count HTTP/1.1\r\n" + LAST))
            self.assertLess(time.monotonic() - start, 5)
            self.assertNotIn(b"200", plain[1].recv(100))
            for client in plain:
                client.close()
            self.assertEqual(server.ask(b"GET /count HTTP/1.1\r\n" + LAST)[-2:], b"20")

    @both
    def test_wrong_certificates(self, backend):
        place = CERTIFICATES
        (place / "chain.pem").write_text((place / "good.pem").read_text() + (place / "ca.pem").read_text())
        subprocess.run(["openssl", "ec", "-aes256", "-passout", "pass:secret", "-in", place / "key.pem", "-out", place / "locked.pem"], check=True, capture_output=True)
        for certificate, key, error in (("names", "key.pem", "the certificate is not a PEM certificate"), ("good.pem", "names", "the key is not a PEM private key"),
                                        ("good.pem", "ca.key", "TLS failed: "), ("good.pem", "locked.pem", "without a password"), ("good.pem", "good.pem", "the key is not")):
            done = subprocess.run([BUILD / f"safe.{backend}", place / certificate, place / key, "1000"], capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=10)
            self.assertIn(error, done.stdout, (certificate, key))

    @both
    def test_nave_client(self, backend):
        with Running("safe", backend, 1000) as server:
            done = subprocess.run([BUILD / f"fetch.{backend}", "GET", f"https://localhost:{server.port}/count", "", "5000"], capture_output=True, text=True,
                                  env={**os.environ, "SSL_CERT_FILE": str(CERTIFICATES / "ca.pem")}, timeout=20)
            self.assertTrue(done.stdout.startswith("200;") and done.stdout.strip().endswith("|0"), done.stdout)


@unittest.skipUnless(nave.exists(), "build the compiler with make first")
class WorkerTests(unittest.TestCase):
    """Several processes that answer for one address."""
    def ask(self, server, path):
        try:
            return server.ask(b"GET %s HTTP/1.1\r\n" % path.encode() + LAST).decode()
        except OSError:
            return ""

    def together(self, server, paths):
        with concurrent.futures.ThreadPoolExecutor(len(paths)) as pool:
            return list(pool.map(lambda path: self.ask(server, path), paths))

    def workers(self, server):
        return Path(f"/proc/{server.process.pid}/task/{server.process.pid}/children").read_text().split()

    def wait(self, condition):
        end = time.monotonic() + 10
        while not condition():
            self.assertLess(time.monotonic(), end)
            time.sleep(0.01)

    @both
    def test_workers(self, backend):
        for place in ("", CERTIFICATES) if shutil.which("openssl") else ("",):
            with self.subTest(place=place), Running("workers", backend, 4, place, "") as server:
                if place:
                    server.secure = trust()
                self.assertIn(" 200 ", self.ask(server, "/"))
                self.wait(lambda: len(self.workers(server)) == 4)
                time.sleep(0.1)
                start = time.monotonic()
                self.assertEqual([answer[9:12] for answer in self.together(server, ["/slow"] * 4)], ["200"] * 4)
                # One process would take 2 seconds, and a handshake can put two requests on one worker.
                self.assertLess(time.monotonic() - start, 1.8 if place else 0.95)
                # A failing request only costs its own worker, which is replaced.
                first = self.workers(server)
                for _ in range(4):
                    self.assertEqual(self.ask(server, "/fail"), "")
                self.wait(lambda: len(self.workers(server)) == 4 and first != self.workers(server))
                os.kill(int(self.workers(server)[0]), signal.SIGKILL)
                self.wait(lambda: len(self.workers(server)) == 4)
                self.assertEqual([answer[9:12] for answer in self.together(server, ["/"] * 40)], ["200"] * 40)
                self.assertIn(" 200 ", self.ask(server, "/end"))
                code, out, error = server.finish()
                self.assertEqual((code, out), (0, "ended\n"))
                self.assertEqual((error.count("division by zero"), error.count("a worker was ended by signal 9")), (4, 1))

    @both
    def test_starts_and_ends(self, backend):
        # Mistakes before the first request end the program, once.
        with Running("workers", backend, 3, "", "stop") as server:
            self.assertEqual(server.finish(), (0, "stopped: this is a worker already\n", ""))
        with Running("workers", backend, 3, "", "crash") as server:
            code, out, error = server.finish()
            self.assertEqual((code, out, error.count("division by zero")), (1, "", 1))
        done = subprocess.run([BUILD / f"workers.{backend}", "1", "", "refused"], capture_output=True, text=True, timeout=10)
        self.assertEqual(done.stdout, "open databases after starting workers;the number of workers is not from 0 to 256;connection is not open\n")
        # Workers end with the program, however it is stopped.
        for sign in (signal.SIGTERM, signal.SIGKILL):
            with Running("workers", backend, 0, "", "") as server:
                self.wait(lambda: len(self.workers(server)) == os.cpu_count())
                workers = self.workers(server)
                server.process.send_signal(sign)
                server.finish()
                self.wait(lambda: not any(Path(f"/proc/{worker}").exists() for worker in workers))

    @both
    def test_late_request(self, backend):
        """A client that connects and says nothing for a while is still served."""
        with Running("workers", backend, 2, "", "") as server, server.connect() as client:
            time.sleep(1.5)
            self.assertIn(" 200 ", self.ask(server, "/"))
            client.sendall(b"GET / HTTP/1.1\r\n" + LAST)
            self.assertIn(b" 200 ", read_all(client))


@unittest.skipUnless(nave.exists(), "build the compiler with make first")
class ClientTests(unittest.TestCase):
    def fetch(self, backend, url, method="GET", body="", timeout=5000):
        done = subprocess.run([BUILD / f"fetch.{backend}", method, url, body, str(timeout)], capture_output=True, text=True, timeout=30)
        self.assertEqual((done.returncode, done.stderr), (0, ""))
        return done.stdout.rstrip("\n")

    def serve(self, answer, pieces=1, wait=0.0, listen=None):
        """Answer one client, and give the port and a list for the request."""
        listener = listen or socket.create_server(("127.0.0.1", 0))
        seen = []

        def run():
            with listener, listener.accept()[0] as client:
                data = b""
                while b"\r\n\r\n" not in data:
                    data += client.recv(65536)
                head = data.split(b"\r\n\r\n")[0]
                length = [int(line[15:]) for line in head.split(b"\r\n") if line.startswith(b"Content-Length:")]
                while length and len(data) < len(head) + 4 + length[0]:
                    data += client.recv(65536)
                seen.append(data)
                step = max(1, len(answer) // pieces)
                try:
                    for at in range(0, len(answer), step):
                        client.sendall(answer[at:at+step])
                        time.sleep(0.001)
                    time.sleep(wait)
                except OSError:
                    pass
        thread = threading.Thread(target=run, daemon=True)
        thread.start()
        self.addCleanup(thread.join, 10)
        return listener.getsockname()[1], seen

    @both
    def test_responses(self, backend):
        ok = b"HTTP/1.1 200 OK\r\n"
        cases = [
            (ok + b"Content-Length: 5\r\nX-A:  b c \r\n\r\ncaf\xc3\xa9", "200;content-length=5;x-a=b c|caf\u00e9"),
            (ok + b"Transfer-Encoding: chunked\r\n\r\n2\r\nab\r\n1;x\r\nc\r\n0\r\nT: 1\r\n\r\n", "200;transfer-encoding=chunked|abc"),
            (ok + b"\r\nuntil the end", "200|until the end"),
            (b"HTTP/1.0 404 Not Found\r\n\r\n", "404|"),
            (b"HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 103 Early\r\nA: b\r\n\r\n" + ok + b"Content-Length: 1\r\n\r\nx", "200;content-length=1|x"),
            (b"HTTP/1.1 204 No Content\r\n\r\n", "204|"), (b"HTTP/1.1 304 \r\nContent-Length: 9\r\n\r\n", "304;content-length=9|"),
            (b"HTTP/1.1 302 Found\r\nLocation: /b\r\nContent-Length: 0\r\n\r\n", "302;location=/b;content-length=0|"),
            (ok + b"Content-Length: 5\r\n\r\nab", "error: connection ended before the response was complete"),
            (b"", "error: connection ended before the response was complete"),
            (ok + b"Transfer-Encoding: chunked\r\n\r\n2\r\nab\r\n", "error: connection ended before the response was complete"),
            (ok + b"Content-Length: 1001\r\n\r\n", "error: response is too large"), (ok + b"\r\n" + b"a" * 2000, "error: response is too large"),
            (ok + b"Content-Length: 1\r\n\r\n\xff", "error: not valid UTF-8 text"), (b"SSH-2.0-x\r\n\r\n", "error: response is not valid HTTP"),
            (b"HTTP/1.1 2 OK\r\n\r\n", "error: response is not valid HTTP"), (ok + b"A : b\r\n\r\n", "error: response is not valid HTTP"),
        ]
        for answer, expected in cases:
            for pieces in (1, len(answer)):
                port, _ = self.serve(answer, pieces)
                self.assertEqual(self.fetch(backend, f"http://127.0.0.1:{port}/"), expected, answer)

    @both
    def test_requests(self, backend):
        answer = b"HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\n"
        port, seen = self.serve(answer)
        self.assertEqual(self.fetch(backend, f"http://localhost:{port}?a=b#c", "HEAD"), "200;content-length=3|")
        self.assertEqual(seen[0], b"HEAD /?a=b HTTP/1.1\r\nHost: localhost:%d\r\nConnection: close\r\n\r\n" % port)
        port, seen = self.serve(answer + b"abc")
        self.assertEqual(self.fetch(backend, f"http://127.0.0.1:{port}/x", "POST", "caf\u00e9"), "200;content-length=3|abc")
        self.assertTrue(seen[0].endswith(b"Content-Length: 5\r\n\r\ncaf\xc3\xa9"))

    @both
    def test_failures(self, backend):
        with socket.create_server(("127.0.0.1", 0)) as listener:
            port = listener.getsockname()[1]
            start = time.monotonic()
            self.assertEqual(self.fetch(backend, f"http://127.0.0.1:{port}/", timeout=200), "error: timed out")
            self.assertLess(time.monotonic() - start, 3)
        self.assertEqual(self.fetch(backend, f"http://127.0.0.1:{port}/"), f"error: 127.0.0.1:{port}: Connection refused")
        port, _ = self.serve(b"HTTP/1.1 200 OK\r\n", wait=1)
        self.assertEqual(self.fetch(backend, f"http://127.0.0.1:{port}/", timeout=200), "error: timed out")
        for url, error in (("x", "URL must start with http:// or https://"),
                           ("http://a b/", "URL contains a space or control character"), ("http://x/\r\nA: b", "URL contains a space or control character"),
                           ("http://u:p@x/", "URL contains a name or password"), ("http://x:0/", "URL has an invalid port"), ("http:///a", "URL has no host")):
            self.assertEqual(self.fetch(backend, url), "error: " + error)
        self.assertEqual(self.fetch(backend, "http://127.0.0.1:1/", "GET /\r\n"), "error: invalid method")

    @both
    def test_both_sides(self, backend):
        with Running("echo", backend, 1000) as server:
            self.assertTrue(self.fetch(backend, f"http://127.0.0.1:{server.port}/a", "PUT", "x" * 500).endswith("\n\n" + "x" * 500))
            # The refusal arrives although the server does not read all of the body.
            self.assertIn("413;", self.fetch(backend, f"http://127.0.0.1:{server.port}/a", "PUT", "x" * 100000))


TLS = """
import "std/net.nave" as net

# Sends a text after a line of plain text, and returns what comes back until the end.
unit Main
    port: Int
    host: Text
    text: Text
    times: Int
    uses network
    out Text
    let plain = try net.Connect("127.0.0.1", port) else error
    do try net.Send(plain, "start\\n") else error
    let connection = try net.Secure(net.Connection(plain, timeout: 3000), host) else error
    var n = 0
    while n < times
        do try net.Send(connection, text) else error
        set n = n + 1
    end
    let sent = net.Send(connection, "\\n")
    var all = 0
    var part = net.Receive(connection)
    while part.ok
        set all = all + size(part.value)
        set part = net.Receive(connection)
    end
    let again = net.Secure(connection, host)
    do net.Close(connection)
    => toText(all) + " " + part.error + ", " + again.error
end
"""


@unittest.skipUnless(nave.exists(), "build the compiler with make first")
@unittest.skipUnless(shutil.which("openssl"), "needs the openssl command for certificates")
class SecureTests(unittest.TestCase):
    """Servers with certificates of an authority that only these tests trust."""
    @classmethod
    def setUpClass(cls):
        cls.place = CERTIFICATES

    def serve(self, certificate, work, before=None, version=None):
        """Accept one client, and do the work on the encrypted connection. Gives the port and what went wrong."""
        listener = socket.create_server(("127.0.0.1", 0))
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(self.place / f"{certificate}.pem", self.place / "key.pem")
        if version:
            context.maximum_version = version
        names, errors = [], []
        context.sni_callback = lambda _, name, __: names.append(name)

        def run():
            with listener, listener.accept()[0] as plain:
                plain.settimeout(10)
                try:
                    if before:
                        before(plain)
                    with context.wrap_socket(plain, server_side=True, suppress_ragged_eofs=False) as client:
                        work(client)
                except OSError as error:
                    errors.append(str(error))
        thread = threading.Thread(target=run, daemon=True)
        thread.start()
        self.addCleanup(thread.join, 10)
        return listener.getsockname()[1], names, errors

    def run_client(self, program, backend, *arguments, trusted="ca"):
        done = subprocess.run([BUILD / f"{program}.{backend}", *map(str, arguments)], capture_output=True, text=True, timeout=30,
                              env={**os.environ, "SSL_CERT_FILE": str(self.place / f"{trusted}.pem"), "SSL_CERT_DIR": str(self.place / "none")})
        self.assertEqual((done.returncode, done.stderr), (0, ""))
        return done.stdout.rstrip("\n")

    def fetch(self, backend, url, method="GET", body="", timeout=5000, **options):
        return self.run_client("fetch", backend, method, url, body, timeout, **options)

    @staticmethod
    def answer(data, pieces=1, seen=None, clean=True):
        def work(client):
            request = b""
            while b"\r\n\r\n" not in request:
                request += client.recv(65536)
            length = [int(line[15:]) for line in request.split(b"\r\n") if line.startswith(b"Content-Length:")]
            while length and len(request) < request.index(b"\r\n\r\n") + 4 + length[0]:
                request += client.recv(65536)
            if seen is not None:
                seen.append(request)
            step = max(1, len(data) // pieces)
            for at in range(0, len(data), step):
                client.sendall(data[at:at+step])
            if clean:
                client.unwrap()
        return work

    @both
    def test_requests(self, backend):
        ok = b"HTTP/1.1 200 OK\r\nContent-Length: %d\r\n\r\n"
        for host, names in (("localhost", ["localhost"]), ("127.0.0.1", [None])):
            for version in (None, ssl.TLSVersion.TLSv1_2):
                seen = []
                port, sent, _ = self.serve("good", self.answer(ok % 3 + b"abc", 9, seen), version=version)
                self.assertEqual(self.fetch(backend, f"https://{host}:{port}/a?b=c"), "200;content-length=3|abc")
                self.assertEqual(seen, [b"GET /a?b=c HTTP/1.1\r\nHost: %s:%d\r\nConnection: close\r\n\r\n" % (host.encode(), port)])
                self.assertEqual(sent, names)
        # Longer than a record and than the buffers of the sockets.
        seen = []
        port, _, _ = self.serve("good", self.answer(ok % 900 + b"y" * 900, 1, seen))
        self.assertEqual(self.fetch(backend, f"https://localhost:{port}/", "POST", "x" * 100000), "200;content-length=900|" + "y" * 900)
        self.assertTrue(seen[0].endswith(b"\r\n\r\n" + b"x" * 100000))

    @both
    def test_refused_certificates(self, backend):
        for certificate, host, reason in (("unknown", "localhost", "unable to get local issuer certificate"), ("name", "localhost", "hostname mismatch"),
                                          ("name", "127.0.0.1", "IP address mismatch"), ("old", "localhost", "certificate has expired")):
            seen = []
            port, _, errors = self.serve(certificate, self.answer(b"HTTP/1.1 200 OK\r\n\r\n", 1, seen))
            self.assertEqual(self.fetch(backend, f"https://{host}:{port}/"), f"error: {host}:{port}: the certificate was refused: {reason}")
            time.sleep(0.05)
            self.assertEqual((seen, len(errors)), ([], 1), certificate)
        # An authority that is not trusted here.
        port, _, _ = self.serve("good", self.answer(b""))
        self.assertIn("the certificate was refused: ", self.fetch(backend, f"https://localhost:{port}/", trusted="other"))

    @both
    def test_other_failures(self, backend):
        # A response without a length could be cut by someone on the way.
        head = b"HTTP/1.1 200 OK\r\n"
        port, _, _ = self.serve("good", self.answer(head + b"\r\nall"))
        self.assertEqual(self.fetch(backend, f"https://localhost:{port}/"), "200|all")
        port, _, _ = self.serve("good", self.answer(head + b"\r\npart", clean=False))
        self.assertEqual(self.fetch(backend, f"https://localhost:{port}/"), "error: the connection was cut off")
        port, _, _ = self.serve("good", self.answer(head + b"Content-Length: 3\r\n\r\nall", clean=False))
        self.assertEqual(self.fetch(backend, f"https://localhost:{port}/"), "200;content-length=3|all")
        port, _, _ = self.serve("good", lambda client: None, before=lambda plain: plain.sendall(b"HTTP/1.1 400 Bad Request\r\n\r\n"))
        self.assertIn(": TLS failed: ", self.fetch(backend, f"https://localhost:{port}/"))
        port, _, _ = self.serve("good", lambda client: None, before=lambda plain: plain.close())
        self.assertRegex(self.fetch(backend, f"https://localhost:{port}/"), "cut off|reset by peer")
        for part in ("before", "after"):
            wait = lambda _: time.sleep(0.6)
            port, _, _ = self.serve("good", wait, before=wait if part == "before" else None)
            start = time.monotonic()
            self.assertIn("timed out", self.fetch(backend, f"https://localhost:{port}/", timeout=200))
            self.assertLess(time.monotonic() - start, 3)

    @both
    def test_connections(self, backend):
        def start(plain):
            data = b""
            while data != b"start\n":
                data += plain.recv(6 - len(data))

        def echo(client):
            data = b""
            while not data.endswith(b"\n"):
                data += client.recv(65536)
            client.sendall(data)
            client.unwrap()
        port, _, _ = self.serve("good", echo, before=start)
        self.assertEqual(self.run_client("tls", backend, port, "localhost", "z" * 50000, 20), "1000001 end of input, localhost: the connection is encrypted already")
        for host, reason in (("", "invalid host name"), (".localhost", "invalid host name"), ("LOCALHOST.example.com", "the certificate was refused: hostname mismatch")):
            port, _, _ = self.serve("good", echo, before=start)
            self.assertIn(f"{host}: {reason}", self.run_client("tls", backend, port, host, "", 0))

        # Plain text that waits before the encryption must not appear after it.
        def early(plain):
            start(plain)
            plain.sendall(b"hello\n")
        port, _, _ = self.serve("good", echo, before=early)
        self.assertIn("TLS failed: ", self.run_client("tls", backend, port, "localhost", "", 0))


@unittest.skipUnless(nave.exists(), "build the compiler with make first")
class SocketTests(unittest.TestCase):
    @both
    def test_lines_text_and_bytes(self, backend):
        with Running("lines", backend, 3, 300) as server:
            self.assertEqual(server.process.stdout.readline(), f"127.0.0.1:{server.port}: Address already in use\n")
            self.assertEqual(server.process.stdout.readline(), "timed out\n")
            with server.connect() as client:
                stream = client.makefile("rb")
                client.sendall("one\r\ntwo\n\ncaf\u00e9\n".encode())
                self.assertEqual([stream.readline() for _ in range(4)], [b"one!\n", b"two!\n", b"!\n", "caf\u00e9!\n".encode()])
                client.sendall(b"bytes\n\x00\xff\x80A")
                self.assertEqual(stream.read(4), b"\x00\xff\x80A")
                client.sendall(b"text\n\xc3")
                time.sleep(0.05)
                client.sendall(b"\xa9")
                self.assertEqual(stream.read(3), "1\u00e9".encode())
                client.sendall(b"last")
                client.shutdown(socket.SHUT_WR)
                self.assertEqual(stream.read(), b"last!\n")
            with server.connect() as client:
                client.sendall(b"text\na\xffb")
                client.recv(100)
            with server.connect() as client:
                client.recv(100)
                status, out, error = server.finish()
            closed = "true false\nconnection is not open\n"
            self.assertEqual((status, error), (0, ""))
            self.assertEqual(out, f"127.0.0.1\nend of input\n{closed}127.0.0.1\nnot valid UTF-8 text\n{closed}"
                                  f"127.0.0.1\ntimed out\n{closed}done true false\n")


@unittest.skipUnless(nave.exists(), "build the compiler with make first")
class BackendTests(unittest.TestCase):
    """The program in examples/backend."""
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.file = Path(directory.name) / "tasks.db"

    def remove(self):
        for file in self.file.parent.glob("tasks.db*"):
            file.unlink()

    def call(self, server, method, path, body=None):
        client = http.client.HTTPConnection("127.0.0.1", server.port, timeout=10)
        client.request(method, path, body if body is None or isinstance(body, str) else json.dumps(body))
        answer = client.getresponse()
        data = answer.read()
        client.close()
        return answer.status, json.loads(data) if data else None, answer.headers

    @both
    def test_tasks(self, backend):
        self.remove()
        with Running("backend", backend, 0, self.file) as server:
            call = lambda *arguments: self.call(server, *arguments)[:2]
            self.assertEqual(call("GET", "/tasks"), (200, []))
            tea = {"id": 1, "title": 'Buy "tea" \u00e9\n\U0001f600', "done": False}
            status, body, headers = self.call(server, "POST", "/tasks", {"title": " " + tea["title"] + " "})
            self.assertEqual((status, body, headers["Location"]), (201, tea, "/tasks/1"))
            self.assertEqual(call("POST", "/tasks", {"title": "Jam"})[0], 201)
            self.assertEqual(call("PUT", "/tasks/2", {"done": True}), (200, {"id": 2, "title": "Jam", "done": True}))
            self.assertEqual(call("PUT", "/tasks/2", {"title": "Jams"}), (200, {"id": 2, "title": "Jams", "done": True}))
            self.assertEqual(call("GET", "/tasks?done=true"), (200, [{"id": 2, "title": "Jams", "done": True}]))
            self.assertEqual(call("GET", "/tasks?done=false"), (200, [tea]))
            self.assertEqual(call("GET", "/tasks/1"), (200, tea))
            for method, path, body, status in (
                    ("GET", "/", None, 404), ("GET", "/tasks/9", None, 404), ("GET", "/tasks/x", None, 404), ("GET", "/tasks/1/2", None, 404),
                    ("GET", "/tasks?done=maybe", None, 400), ("POST", "/tasks", "{", 400), ("POST", "/tasks", "", 400), ("POST", "/tasks", "[]", 422),
                    ("POST", "/tasks", {"title": 5}, 422), ("POST", "/tasks", {"title": " "}, 422), ("POST", "/tasks", {"title": "x" * 201}, 422),
                    ("PUT", "/tasks/1", {"done": "yes"}, 422), ("PUT", "/tasks/9", {"done": True}, 404), ("PATCH", "/tasks/1", {}, 405), ("DELETE", "/tasks", None, 405)):
                answer = call(method, path, body)
                self.assertEqual(answer[0], status, (method, path, body, answer))
                self.assertIn("error", answer[1])
            self.assertEqual(call("DELETE", "/tasks/1"), (204, None))
            self.assertEqual(call("DELETE", "/tasks/1")[0], 404)
        # The stored tasks and the next id survive the end of the process.
        with Running("backend", backend, 0, self.file) as server:
            self.assertEqual(self.call(server, "GET", "/tasks")[1], [{"id": 2, "title": "Jams", "done": True}])
            self.assertEqual(self.call(server, "POST", "/tasks", {"title": "'); DROP TABLE tasks; --"})[1]["id"], 3)
            self.assertEqual(self.call(server, "DELETE", "/tasks/3")[0], 204)
            self.assertEqual(self.call(server, "POST", "/tasks", {"title": "c"})[1]["id"], 4)
            # A change that cannot be stored gives an error, and the server goes on.
            with contextlib.closing(sqlite3.connect(self.file)) as other:
                other.execute("CREATE TRIGGER refuse BEFORE INSERT ON tasks BEGIN SELECT RAISE(ABORT, 'secret'); END")
                self.assertEqual(self.call(server, "POST", "/tasks", {"title": "d"})[:2], (500, {"error": "the database does not work"}))
                other.execute("DROP TRIGGER refuse")
                self.assertEqual(other.execute("SELECT * FROM tasks").fetchall(), [(2, "Jams", 1), (4, "c", 0)])
        self.remove()
        self.file.write_text("not a database " * 100)
        done = subprocess.run([BUILD / f"backend.{backend}", "0", self.file], capture_output=True, text=True, timeout=10)
        self.assertRegex(done.stdout, f"^Listening on .*\n{self.file}: file is not a database\n$")

    @both
    def test_concurrent_clients(self, backend):
        self.remove()
        with Running("backend", backend, 0, self.file) as server:
            failures = []

            def work(name):
                try:
                    for i in range(15):
                        status, task, _ = self.call(server, "POST", "/tasks", {"title": f"{name}-{i}"})
                        assert (status, task["title"]) == (201, f"{name}-{i}")
                        assert self.call(server, "PUT", f"/tasks/{task['id']}", {"done": True})[0] == 200
                        if i % 3 == 0:
                            assert self.call(server, "DELETE", f"/tasks/{task['id']}")[0] == 204
                except BaseException as error:
                    failures.append(repr(error))
            threads = [threading.Thread(target=work, args=(n,)) for n in range(8)]
            for thread in threads:
                thread.start()
            for thread in threads:
                thread.join()
            self.assertEqual(failures, [])
            tasks = self.call(server, "GET", "/tasks")[1]
            self.assertEqual(len({task["id"] for task in tasks}), 80)
            self.assertTrue(all(task["done"] for task in tasks))
            with contextlib.closing(sqlite3.connect(self.file)) as other:
                self.assertEqual(other.execute("SELECT count(*), sum(done), max(id) <= 120 FROM tasks").fetchall(), [(80, 80, 1)])


if __name__ == "__main__":
    unittest.main()
