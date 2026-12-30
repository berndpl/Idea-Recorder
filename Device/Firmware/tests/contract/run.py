"""Runs the contract clients against the product's server with invented notes and prints a JSON report (simulated).

Usage: run.py <contract_server> [--only name]. Exit code 0 if every check passed. Loopback only.
"""
import json
import os
import socket
import subprocess
import sys
import threading
import time
import traceback

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ble_client                                      # noqa: E402
import extension_client                                # noqa: E402
import http_client                                     # noqa: E402
import self_test                                       # noqa: E402
from ble_client import COMMANDS, EXTENSION, NEARBY, NETWORK, REPLIES, STATUS, Lost, NotPaired, Phone, Refused   # noqa: E402
from http_client import Client, Status                 # noqa: E402

KEY = "sk-invented-QWXZKVJP-9876543210-wxyz"
FIRST = "2030-01-02T03:05:05Z"                          # creation time of note 2


class Server:
    def __init__(self):
        self.process = subprocess.Popen([sys.argv[1]], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        ready = self.process.stdout.readline().split()
        assert ready and ready[0] == "ready", self.process.stderr.read()
        self.http, self.ble = int(ready[1]), int(ready[2])
        self.phones = []

    def __call__(self, line):
        self.process.stdin.write(line + "\n")
        self.process.stdin.flush()
        reply = self.process.stdout.readline().rstrip("\n")
        assert reply.startswith("ok"), "%s: %r" % (line, reply)
        return reply[3:]

    def client(self):
        return Client(self.http, wait=0.1)

    def phone(self, identity="phone", mtu=185, pair=True, **more):
        p = Phone(self.ble, identity, mtu, **more)
        self.phones.append(p)
        if pair and not p.encrypted:
            self("connect on")
            assert p.pair() == 0
            self("connect off")
        if pair:
            p.open()
        return p

    def end(self):
        for p in self.phones:
            assert not [t for t in p.trace if "unpaired" in t or "too long" in t], p.trace
            p.close()
        self.process.stdin.close()
        code = self.process.wait(20)
        errors = self.process.stderr.read()
        assert code == 0 and not errors, "the server ended with %s: %s" % (code, errors[-2000:])


def fails(code, call, *args):
    """The call must answer with this status and a plain sentence. Returns the answer."""
    try:
        call(*args)
    except Status as e:
        assert e.code == code, "expected %d, got %s" % (code, e)
        return e
    raise AssertionError("expected %d, but it succeeded" % code)


def refuses(reason, call, *args):
    try:
        call(*args)
    except Refused as e:
        assert str(e) == reason, "expected %s, got %s" % (reason, e)
        return
    raise AssertionError("expected %s, but it succeeded" % reason)


def until(check, seconds=5):
    end = time.time() + seconds
    while not check():
        assert time.time() < end, "did not happen in time"
        time.sleep(0.02)


# ---- HTTP -------------------------------------------------------------------------

def AC_APP_1_lists_of_every_length(s):
    c = s.client()
    for full in ("minimal", "full"):
        for n in (0, 1, 50, 51, 120):
            s("notes %d %s" % (n, full))
            notes = c.notes()
            assert [x["num"] for x in notes] == [2 * i for i in range(n, 0, -1)]
            assert all(("insights" in x) == (full == "full") for x in notes)
            if full == "minimal":
                assert all(set(x) == {"num", "hasText", "createdUtc"} and not x["hasText"] for x in notes)
    whole = c.data("GET", "/api/notes")
    assert whole["offset"] == 0 and whole["limit"] == 50 and len(whole["items"]) == 50 and whole["total"] == 120
    assert len(c.data("GET", "/api/notes?offset=100&limit=50")["items"]) == 20
    assert c.data("GET", "/api/notes?offset=500&limit=50")["items"] == []
    for bad in ("offset=-1", "offset=x", "limit=0", "limit=", "offset=99999999999"):
        fails(400, c.data, "GET", "/api/notes?" + bad)


def AC_APP_1_T_04_minimal_and_full_note(s):
    s("add 7 1893553445 1600 full")
    s("add 8 0 1600 minimal")
    s("add 9 1893553447 1600 full")
    s("plain 9")
    s("add 10 1893553448 1600 minimal")
    s("state 10 4")
    c = s.client()
    s("online on")
    silent, plain, undated, full = c.notes()
    assert silent["noSpeech"] is True and "makesInsights" not in silent                # nothing will come for it
    assert plain["markdown"]["skipped"] == "too short"
    assert undated["createdUtc"] == "" and "insights" not in undated and undated["makesInsights"] is True
    assert full["createdUtc"] == "2030-01-02T03:04:05Z" and full["model"] == "example-model+other-model" and full["languages"] == "de,en"
    i = full["insights"]
    assert set(i) == {"title", "topic", "mindMapCenter", "madeBy", "takeaways", "mindMapBranches", "estimatedCostUSD", "visualMark", "actions", "reflection"}
    assert i["takeaways"][0] == 'Plant "two" rows' and i["actions"]["places"] == [{"name": "Garden shop", "query": "garden shop, Example Town"}]
    assert i["actions"]["meeting"]["attendees"] == ["Ada"] and i["reflection"]["nextSteps"] == ["Draw a map"]
    assert full["moments"] == [1000, 2450] and "moments" not in undated
    assert full["markdown"] == {"model": "example-formatter", "estimatedCostUSD": 0.0004}
    s("online off")
    assert all("makesInsights" not in n for n in c.notes())                            # X-READ-9


def T_03_a_recording_in_the_middle_of_the_listing(s):
    s("notes 60 minimal")
    c, grown = s.client(), []

    def once():
        if not grown:
            grown.append(s("add 500 1893563445 100 minimal"))
    try:
        c.notes(between=once)
        raise AssertionError("a pass over a changed list must be refused")
    except http_client.Wrong:
        pass
    assert len(c.notes()) == 61


def X_READ_1_a_large_page_is_streamed(s):
    s("notes 50 full")
    for i in range(1, 51):
        s("long %d" % (2 * i))
    c = s.client()
    body = c.success("GET", "/api/notes?offset=0&limit=50", "application/json")
    assert len(body) > 200000 and len(c.notes()) == 50, len(body)   # over four times what is kept in memory


def X_HTTP_5_a_note_that_cannot_be_read(s):
    s("notes 3 full")
    c = s.client()
    for card in ("rows", "parts", "missing", "foreign"):
        s("card " + card)
        # A page the Recorder sent before may come from its memory, but then it is whole: c.notes() checks every field.
        assert fails(503, c.data, "GET", "/api/notes?offset=0&limit=49").headers["retry-after"] == "5"
        if card == "parts":
            assert len(c.notes()) == 3
        if card == "parts":
            fails(503, c.success, "GET", "/txt?num=2", "text/plain")
        c.device() if card != "rows" else fails(503, c.device)                         # networks and key stay reachable
        s("card ok")
        assert len(c.notes()) == 3


def X_READ_files(s):
    s("notes 2 full")
    s("compact 4")
    s("screenshot screenshot-0001.png 300")
    s("screenshot screenshot-0015-20300102-1352-note-16-menu.png 40000")
    s("screenshot Private.png 20")
    c = s.client()
    assert c.text(2) == "Note 2: plant two rows.\nGr\u00fc\u00dfe \U0001F331" and c.markdown(4).startswith("# Garden")
    assert len(c.wav(2)) == 44 + 3200 and len(c.mp3(4)) == 20003
    assert [x["size"] for x in c.screenshots()] == [300, 40000]
    assert len(c.screenshot("screenshot-0015-20300102-1352-note-16-menu.png")) == 40000
    fails(404, c.mp3, 2)                                                              # the app then takes the WAV
    for route in ("/txt?num=99", "/md?num=99", "/wav?num=99", "/screenshot?name=screenshot-0002.png", "/screenshot?name=Private.png",
                  "/screenshot?name=..%2F..%2Fnotes", "/", "/index.html", "/api", "/notes", "/api/notes/", "/delete?num=2", "/favicon.ico"):
        fails(404, c.success, "GET", route, "text/plain")
    for route in ("/txt", "/txt?num=", "/txt?num=0", "/wav?num=-1", "/wav?num=2x"):
        fails(400, c.success, "GET", route, "text/plain")
    fails(405, c.success, "POST", "/api/notes", "application/json", {})
    fails(405, c.success, "GET", "/api/radio?station=1", "application/json")
    assert len(c.notes()) == 2


def X_WRITE_every_change(s):
    s("notes 1 full")
    c = s.client()
    d = c.device()
    assert d["name"] == "Ideas Recorder Test" and d["battery"] == 87 and d["wifi"]["ssid"] == "Example Net" and d["wifi"]["ip"] == "192.168.7.20"
    assert d["storage"]["parts"]["wav"] == 3244 and d["openai"] == {"configured": False}
    c.radio(3)
    assert c.device()["radio"]["station"] == 3
    for bad in ("4", "-1", "x", ""):
        fails(400, c.radio, bad)
    c.reflection("pressure-test")
    assert c.device()["reflection"]["perspective"] == "pressure-test"
    fails(400, c.reflection, "other")
    assert c.device()["reflection"]["perspective"] == "pressure-test"
    fails(409, c.check_api_key)
    for bad in ("sk-" + "x" * 16, "sk-" + "x" * 198, "xx-" + "x" * 40, "sk-with a space 0123456789", ""):
        fails(400, c.save_key, bad)
    assert c.save_key(KEY)["hint"] == "wxyz"
    assert c.device()["openai"]["status"] == "unknown" and c.check_api_key() == "working"
    c.save_key("sk-" + "bad" * 6)
    assert c.check_api_key() == "invalid"
    s("keybusy on")
    fails(503, c.check_api_key)
    assert c.remove_key() == {"configured": False} and s("holds sk-") == "no"
    s("broken on")
    fails(503, c.radio, 1), fails(503, c.reflection, "classic"), fails(503, c.save_key, KEY), fails(503, c.save_wifi, "Net", "")
    s("broken off")
    assert c.device()["radio"]["station"] == 3 and c.device()["wifi"]["saved"] == ["Example Net"] and s("outgoing") == "0"


def AC_SET_3_AC_SET_4_networks_over_http(s):
    c = s.client()
    fails(409, c.remove_wifi, "Example Net")
    fails(404, c.remove_wifi, "Unknown")
    emoji = "\U0001F331" * 8                                                          # 32 bytes
    for name, password in (("", ""), ("n" * 33, ""), (emoji + "x", ""), ("a\nb", ""), ("Net", "1234567"), ("Net", "p" * 64), ("Net", "12345678\n")):
        fails(400, c.save_wifi, name, password)
    assert c.device()["wifi"]["saved"] == ["Example Net"]
    for i, (name, password) in enumerate((("n", ""), ("n" * 32, "12345678"), (emoji, "p" * 63), ("\"<b>&+=%'", "\u00fc+&=% pass"))):
        assert name in c.save_wifi(name, password)
    assert len(c.device()["wifi"]["saved"]) == 5
    fails(409, c.save_wifi, "Sixth", "")
    assert "Example Net" in c.save_wifi("Example Net", "")                            # known: always possible, keeps the password
    assert s("holds example-password") == "yes"
    c.save_wifi("n" * 32, "changed-password")
    assert s("holds changed-password") == "yes"
    assert "n" * 32 not in c.remove_wifi("n" * 32) and s("holds changed-password") == "no"
    assert b"example-password" not in c.traffic


def AC_SET_5_no_browser(s):
    s("notes 1 full")
    c = s.client()
    routes = (("GET", "/api/notes"), ("GET", "/wav?num=2"), ("POST", "/api/radio?station=3"), ("POST", "/api/wifi"), ("POST", "/api/openai-key/remove"))
    for headers in (["Origin: http://example.com"], ["Origin: null"], ["Origin: http://127.0.0.1"], ["Sec-Fetch-Site: cross-site"],
                    ["Sec-Fetch-Site: same-site"], ["Sec-Fetch-Site: same-origin"]):
        for method, route in routes:
            code, _, _ = c.exchange(method, route, {"ssid": "Evil", "password": ""} if route == "/api/wifi" else None, headers)
            assert code == 403, (code, headers, route)
    for host in ("example.com", "127.0.0.1.example.com", "recorder.local.example.com", "2130706433", "[::1]", "1.2.3", "1.2.3.4.5", "local", ".local", ""):
        got = c.raw(("POST /api/wifi HTTP/1.1\r\nHost: %s\r\nContent-Length: 9\r\n\r\nssid=Evil" % host).encode())
        assert got.startswith(b"HTTP/1.1 403"), (host, got[:40])
    preflight = c.raw(b"OPTIONS /api/wifi HTTP/1.1\r\nHost: 127.0.0.1\r\nOrigin: http://example.com\r\nAccess-Control-Request-Method: POST\r\n\r\n")
    assert preflight.startswith(b"HTTP/1.1 403") and b"access-control" not in preflight.lower()
    for host in ("192.168.7.20", "192.168.7.20:80", "ideas-recorder.local", "Ideas-Recorder.local.:80", "localhost"):
        assert c.raw(("GET /api/device HTTP/1.1\r\nHost: %s\r\n\r\n" % host).encode()).startswith(b"HTTP/1.1 200")
    d = c.device()
    assert d["wifi"]["saved"] == ["Example Net"] and d["radio"]["station"] == 1


def X_HTTP_silent_connections_do_not_keep_the_app_away(s):
    s("notes 3 full")
    many = [socket.create_connection(("127.0.0.1", s.http)) for _ in range(20)]
    for one in many: one.sendall(b"GET /api/no")                                      # and nothing more
    begun = time.monotonic()
    got = s.client().raw(b"GET /api/notes HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n", timeout=60)
    assert got.startswith(b"HTTP/1.1 200 "), got[:80]
    took = time.monotonic() - begun
    for one in many: one.close()
    assert took < 25, took                                                             # 7 rounds of 10 s without the rule


def X_HTTP_broken_huge_and_many_requests(s):
    s("notes 3 full")
    c = s.client()
    head = b"GET /api/device HTTP/1.1\r\nHost: 127.0.0.1\r\n"
    for data, code in ((b"\r\n\r\n", 400), (b"GET\r\n\r\n", 400), (b"GET / HTTP/3.0\r\n\r\n", 505), (b"GET http://x/ HTTP/1.1\r\nHost: x\r\n\r\n", 400),
                       (b"GET /api/device HTTP/1.1\r\n\r\n", 400), (head + b"Host: two\r\n\r\n", 400), (head + b"broken\r\n\r\n", 400), (head + b"A b: c\r\n\r\n", 400),
                       (head + b"Content-Length: x\r\n\r\n", 400), (head + b"Content-Length: 1\r\nContent-Length: 2\r\n\r\n", 400), (head + b"X: \0\r\n\r\n", 400),
                       (head + b"Transfer-Encoding: chunked\r\n\r\n", 501), (b"GET /" + b"a" * 2000 + b" HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n", 414),
                       (head + b"X: " + b"y" * 9000 + b"\r\n\r\n", 431), (b"POST /api/wifi HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: 5000\r\n\r\n" + b"z" * 5000, 413),
                       (b"GET /txt?num=%zz HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n", 400), (b"GET /txt?num=2&num=4 HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n", 400)):
        got = c.raw(data)
        assert got.startswith(b"HTTP/1.1 %d " % code), (data[:60], got[:60])
    slow = socket.create_connection(("127.0.0.1", s.http))                            # a request that arrives byte by byte
    for b in head + b"\r\n":
        slow.sendall(bytes([b]))
    assert slow.recv(100).startswith(b"HTTP/1.1 200")
    idle = [socket.create_connection(("127.0.0.1", s.http)) for _ in range(2)]         # says nothing, holds two of three tasks
    wrong = []

    def one():
        try:
            assert len(s.client().notes()) == 3
        except Exception as e:                         # noqa: BLE001
            wrong.append(repr(e))
    threads = [threading.Thread(target=one) for _ in range(100)]
    [t.start() for t in threads], [t.join() for t in threads]
    assert not wrong, wrong[:3]
    [i.close() for i in idle]


def X_HTTP_5_one_large_file_at_a_time(s):
    s("add 2 1893553445 30000000 full")                                                # a WAV of about half an hour
    s("add 4 1893553446 9000 full")                                                    # above 16 KB
    s("add 6 1893553447 1600 full")
    c = s.client()
    reader = socket.socket()
    reader.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 8192)                       # a fixed window: the system must not read for us
    reader.connect(("127.0.0.1", s.http))
    reader.sendall(b"GET /wav?num=2 HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n")
    assert reader.recv(100).startswith(b"HTTP/1.1 200")
    e = fails(503, c.success, "GET", "/wav?num=4", "audio/wav")
    assert e.headers["retry-after"] == "5"
    begin = time.time()
    c.text(4), c.wav(6), c.device(), c.notes()                                         # small answers in between
    assert time.time() - begin < 2
    until(lambda: "X2" in s("events"), 24)                                             # it takes no more bytes: dropped after 15 s,
    assert time.time() - begin > 14                                                    # counted from the last ones the Mac took for it
    begin = time.time()
    assert len(c.success("GET", "/wav?num=4", "audio/wav")) == 18044 and time.time() - begin < 2
    reader.close()


def AC_APP_7_cut_in_the_middle_of_a_file(s):
    s("add 2 1893553445 100000 full")
    c = s.client()
    size = len(c.wav(2))
    for percent in (10, 50, 90):
        s("cut %d" % (size * percent // 100))
        try:
            c.wav(2)
            raise AssertionError("a cut file looked complete")
        except http_client.Wrong:
            pass
        s("cut -1")
        assert len(c.wav(2)) == size
    s("cutreads 5")                                                                    # the card fails after the header was sent
    try:
        c.wav(2)
        raise AssertionError("a file with a card error looked complete")
    except http_client.Wrong:
        pass
    s("cutreads -1")
    assert len(c.wav(2)) == size


def AC_LOC_1_sync_off_and_on(s):
    s("add 2 1893553445 30000000 full")
    c = s.client()
    assert s("announced") == "Ideas Recorder Test:80"
    reader = socket.create_connection(("127.0.0.1", s.http))
    reader.sendall(b"GET /wav?num=2 HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n")
    reader.recv(100)
    s("sync off")
    reader.settimeout(3)
    while reader.recv(1 << 20):                                                        # the running download ends
        pass
    assert s("announced") == ""

    def closed():
        try:
            socket.create_connection(("127.0.0.1", s.http), 1).close()
            return False
        except OSError:
            return True
    until(closed)
    s("connect on")
    time.sleep(0.5)
    assert closed() and s("announced") == ""                                           # Connect does not turn it on
    s("connect off")
    p = s.phone()
    assert p.list()[0][0] == 2                                                         # Bluetooth still works
    s("sync on")
    until(lambda: s("announced") != "" and not closed())


# ---- Bluetooth ----------------------------------------------------------------------

def AC_APP_2_every_command_at_every_packet_size(s):
    s("add 7 1893553445 3000 full")
    s("add 8 0 20 minimal")
    s("compact 7")
    c = s.client()
    wav, mp3 = c.wav(7), c.mp3(7)
    for mtu in (23, 185, 517):
        p = s.phone(mtu=mtu)
        assert p.mtu == mtu
        assert p.list() == [(8, 84, "", False), (7, 6044, "2030-01-02T03:04:05Z", True)]
        assert p.text(7) == c.text(7)
        for codec, want in (("pcm", wav), ("mp3", mp3), ("best", mp3)):
            for offset in (0, 1, len(want) // 2, len(want) - 1, len(want)):
                if mtu == 23 and len("H%s 7 %d 0 0 %d" % ("pcm" if codec == "pcm" else "mp3", len(want), offset)) > 20:
                    refuses("failed", p.audio, 7, codec, offset)                      # no header fits: see core/ble/protocol.h
                    continue
                r = p.audio(7, codec, offset)
                assert r.payload == want[offset:] and r.bytes == len(want)
                if mtu > 23:                            # with 20 bytes the header has no room for them
                    assert r.samples == 3000 and r.rate == 16000
            refuses("bad command", p.audio, 7, codec, len(want) + 1)
        assert p.audio(8, "best").kind == "pcm"
        refuses("not ready", p.audio, 8, "mp3")
        refuses("not found", p.text, 8), refuses("not found", p.text, 99), refuses("not found", p.audio, 99, "best")
        for bad in ("", "help", "list 1", "text", "text x", "text 0", "text -7", "text 7 7", "get 7 0", "get 7 0 wav", "get 7 0 adpcm", "get 7 -1 mp3",
                    "get 7 99999999999 mp3", "delete 7", "delete 7 now", "delete 7 2030-13-02T03:04:05Z", "text " + "7" * 70, "stop now", "\0\xff"):
            refuses("bad command", p.request, bad)
        p.close()
    s("encoder on")
    p = s.phone()
    refuses("not ready", p.audio, 8, "best"), refuses("not ready", p.audio, 8, "mp3")
    assert p.audio(8, "pcm").kind == "pcm"


def AC_APP_2_lists(s):
    p = s.phone()
    r = p.request("list")
    assert r.kind == "list" and r.bytes == 0 and r.payload == b""
    for n in (1, 50, 51, 120):
        s("notes %d full" % n)
        listed = p.list()
        assert [(a, d) for a, _, d, _ in listed] == [(x["num"], x["createdUtc"]) for x in s.client().notes()]   # X-ID
    for card in ("rows", "missing", "foreign"):
        s("card " + card)
        refuses("failed", p.list)
    s("card parts")
    refuses("failed", p.text, 2)
    s("card ok")
    assert len(p.list()) == 120


def X_BLE_5_a_new_command_replaces_the_old(s):
    s("add 2 1893553445 2000000 full")
    p = s.phone(mtu=517)
    r = p.audio(2, "pcm", progress=lambda r: len(r.payload) < 50000)
    assert not r.done
    p.write(COMMANDS, b"text 2")
    packets = []
    while not packets or packets[-1] != b"Eok":
        packets.append(p.notification(REPLIES))
    first = [i for i, x in enumerate(packets) if x.startswith(b"Htext")]
    assert len(first) == 1 and all(x[:1] == b"D" for x in packets[:first[0]])
    collected = ble_client.Receiver()
    assert [collected.feed(x) for x in packets[first[0]:]][-1]
    p.audio(2, "pcm", progress=lambda r: len(r.payload) < 50000)
    p.write(COMMANDS, b"stop")
    time.sleep(0.5)
    while not p.notes[REPLIES].empty():
        assert p.notes[REPLIES].get()[:1] != b"E"
    try:
        p.notification(REPLIES, 0.5)
        raise AssertionError("stop did not stop")
    except Lost:
        pass
    assert p.text(2)
    a, b = s.phone("one", mtu=517), s.phone("two", mtu=517)                            # each phone has its own reply
    done = []
    t = threading.Thread(target=lambda: done.append(a.audio(2, "pcm").payload))
    t.start()
    for _ in range(20):
        assert b.text(2)
    t.join()
    assert len(done[0]) == 4000044


def AC_APP_8_delete(s):
    s("notes 5 full")
    s("add 20 0 100 minimal")
    p = s.phone()
    refuses("not found", p.delete, 99, FIRST), refuses("changed", p.delete, 2, "2031-01-02T03:05:05Z"), refuses("changed", p.delete, 2, "")
    refuses("changed", p.delete, 20, FIRST)
    p.delete(20, "")
    refuses("not found", p.delete, 20, "")
    s("card removal")
    refuses("failed", p.delete, 2, FIRST)
    s("card ok")
    p.delete(2, FIRST)
    assert [n[0] for n in p.list()] == [10, 8, 6, 4] and "R2" in s("events") and "R20" in s("events")
    s("use 4")
    begin = time.time()
    refuses("busy", p.delete, 4, "2030-01-02T03:06:05Z")
    assert 5 < time.time() - begin < 10
    refuses("changed", p.delete, 4, FIRST)                                             # a wrong time is told at once
    threading.Timer(1, lambda: s("free 4")).start()                                    # let go in time
    p.delete(4, "2030-01-02T03:06:05Z")
    s("add 4 1893563445 100 minimal")                                                  # the number, used again by another note
    refuses("changed", p.delete, 4, "2030-01-02T03:06:05Z")
    assert 4 in [n[0] for n in p.list()]


def X_BLE_5_a_new_command_replaces_a_waiting_delete(s):
    s("notes 3 full")
    p = s.phone()
    s("use 2")
    p.write(COMMANDS, ("delete 2 " + FIRST).encode())
    time.sleep(0.5)
    assert len(p.list()) == 3
    s("free 2")
    try:
        raise AssertionError("an answer nobody waits for: %r" % p.notification(REPLIES, 9))
    except Lost:
        pass
    assert len(p.list()) == 3                                                          # given up, so not deleted behind its back


def X_HTTP_a_stalled_reader_is_dropped_after_15_s(s):
    s("add 2 1893553445 30000000 full")
    reader = socket.create_connection(("127.0.0.1", s.http))
    reader.sendall(b"GET /wav?num=2 HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n")
    reader.recv(100)
    s("stall on")                                                                      # nothing moves, whatever the Mac would buffer
    begin = time.time()
    until(lambda: "X2" in s("events"), 17)
    assert time.time() - begin > 14, time.time() - begin
    s("stall off")
    reader.close()


def X_DEL_not_while_downloading(s):
    s("add 2 1893553445 30000000 full")
    p = s.phone()
    reader = socket.create_connection(("127.0.0.1", s.http))
    reader.sendall(b"GET /wav?num=2 HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n")
    reader.recv(100)
    refuses("busy", p.delete, 2, "2030-01-02T03:04:05Z")
    reader.close()
    p.delete(2, "2030-01-02T03:04:05Z")
    assert s.client().notes() == []


def REQ_PWR_3_a_stalled_reply_is_dropped(s):
    s("add 2 1893553445 2000000 full")
    p = s.phone(mtu=517)
    p.audio(2, "pcm", progress=lambda r: len(r.payload) < 50000)
    p.freeze(True)
    until(lambda: "X2" in s("events"), 11)
    p.freeze(False)
    time.sleep(0.5)                                                                    # what the radio still held of the old reply
    assert p.text(2)


def AC_APP_7_T_09_link_lost_and_resumed(s):
    s("add 2 1893553445 1600000 full")                                                 # 100 s of audio
    wav = s.client().wav(2)
    got = b""
    for percent in (10, 50, 90):
        p = s.phone(mtu=517)
        goal = len(wav) * percent // 100
        r = p.audio(2, "best", len(got), progress=lambda r: len(got) + len(r.payload) < goal)
        got += r.payload
        p.close()
        until(lambda: s("events").split()[-1] == "X2")
    got += s.phone(mtu=517).audio(2, "best", len(got)).payload                          # REQ-IDE-9
    assert got == wav


def AC_APP_6_two_passes_over_each_link(s):
    s("notes 12 full")
    s("add 100 0 700 minimal")
    s("screenshot screenshot-0001.png 300")
    wifi = http_client.Library()
    first = wifi.sync(s.client())
    count = wifi.fetched
    assert wifi.sync(s.client()) == first and wifi.fetched == count and len(wifi.notes) == 13
    for extended in (True, False):
        p, lib = s.phone(mtu=517), ble_client.Library(extended)
        lib.sync(p)
        count = lib.fetched
        lib.sync(p)
        assert lib.fetched == count
        if extended:
            assert set(lib.notes) == set(wifi.notes)
            for key, note in lib.notes.items():
                assert note["audio"] == wifi.notes[key]["wav"] and note.get("text") == wifi.notes[key].get("text")
        else:
            assert lib.notes == {} and lib.skipped == 26                               # AC-APP-18: skipped, no error, nothing lost


def AC_APP_15_deleting_the_only_note(s):
    s("add 2 1893553445 700 full")
    p, lib = s.phone(), ble_client.Library(True)
    lib.sync(p)
    key = (2, "2030-01-02T03:04:05Z")
    assert key in lib.notes
    lib.marked.add(key)
    s("card rows"), s("use 2")
    p.timeout = 20
    refuses("failed", lib.sync, p)
    assert key in lib.notes                                                            # an unreadable card proves nothing
    s("card ok"), s("free 2")
    lib.sync(p)
    assert lib.notes == {} and p.request("list").bytes == 0


# ---- Pairing, setup and extension ------------------------------------------------------

def AC_LOC_2_unpaired_phones(s):
    s("notes 2 full")
    paired = s.phone("known")
    p = s.phone("stranger", pair=False)
    for attempt in range(20):
        assert p.pair() == 1
    assert s("address") == "1"                                                         # refused is not failed
    for c in (NEARBY, EXTENSION):
        denied(p.read, c)
    for c in (NETWORK, COMMANDS, EXTENSION):
        denied(p.write, c, b"list")
    for c in (NEARBY, REPLIES, EXTENSION):
        denied(p.subscribe, c)
    assert p.read(STATUS) == b"closed" and len(paired.list()) == 2 and paired.name == "Ideas Recorder Test" == s.client().device()["name"]
    s("connect on")
    assert p.pair(agree=False) == 2 and p.pair() == 0
    p.open()
    s("connect off")
    assert len(p.list()) == 2 and len(s.phone("stranger", pair=False).read(NEARBY)) >= 0   # remembered
    s("connect on")
    q = s.phone("clumsy", pair=False)
    assert [q.pair(agree=False) for _ in range(3)] == [2, 2, 2] and s("address") == "2"


def denied(call, *args):
    try:
        call(*args)
    except NotPaired:
        return
    raise AssertionError("an unpaired phone got through")


def setup(s, identity="phone"):
    p = s.phone(identity)
    p.subscribe(STATUS), p.subscribe(NEARBY)
    return p


def AC_CON_2_setup_over_bluetooth(s):
    p = setup(s)
    assert p.read(STATUS) == b"closed"
    assert p.join("Example Net", "example-password") == ["closed"]                     # only while Connect is open
    s("connect on")
    assert p.notification(STATUS) == b"ready" and s("screen") == "3 0 up Example Net"
    until(p.nearby)
    names = p.nearby()
    assert names[:4] == ["Example Net", "Caf\u00e9 \"4\" <b>", "Open Net", "Slow Net"] and names[4].startswith("Neighbor number 0") and len(p.read(NEARBY)) <= 500
    assert p.join("Open Net", "") == ["saved 192.168.7.20"]                            # REQ-CON-5
    s("connect off"), s("forget")
    assert p.notification(STATUS) == b"closed"
    until(lambda: "down" in s("screen"))
    s("connect on")
    assert p.notification(STATUS) == b"ready" and s("screen").startswith("1 0 down")
    assert p.join("Slow Net", "wrong-password") == ["joining", "failed"]
    assert s("screen") == "4 1 down Slow Net" and s("holds wrong-password") == "no"
    assert p.join("Nowhere", "") == ["joining", "failed"] and s("screen") == "4 2 down Nowhere"
    for name, password in (("", ""), ("n" * 33, ""), ("Net", "1234567"), ("Net", "p" * 64), ("Net", "12345678\nmore")):
        assert p.join(name, password) == ["invalid"]
    p.write(NETWORK, b"no line feed")
    assert p.notification(STATUS) == b"invalid" and s("screen").startswith("4 4 down")
    assert p.join("Slow Net", "slow-password") == ["joining", "joined 192.168.7.20"]   # without reopening
    assert s("screen") == "3 0 up Slow Net" and s("holds slow-password") == "yes"
    s("connect off")
    assert p.notification(STATUS) == b"closed"


def AC_CON_4_and_two_phones(s):
    s("forget")
    until(lambda: "down" in s("screen"))
    a, b = setup(s, "one"), setup(s, "two")
    while a.notification(STATUS) != b"closed":                                         # from pairing the second one
        pass
    s("connect on")
    assert a.notification(STATUS) == b.notification(STATUS) == b"ready"
    a.write(NETWORK, b"Slow Net\nslow-password")
    got = a.notification(STATUS)
    assert got == b"joining", got
    assert b.join("Open Net", "") == ["invalid"]                                       # REQ-CON-9: only its sender hears it
    a.close()                                                                          # REQ-CON-6
    until(lambda: s("screen") == "3 0 up Slow Net", 6)
    back = s.phone("one")
    assert back.read(STATUS) == b"joined 192.168.7.20"
    back.subscribe(STATUS)
    back.read(STATUS)
    until(lambda: not back.notes[STATUS].empty())
    assert back.notification(STATUS) == b"ready"                                        # today's app needs it to send again
    s("connect off"), s("forget")
    until(lambda: "down" in s("screen"))
    s("connect on")
    b = setup(s, "two")
    b.write(NETWORK, b"Slow Net\nslow-password")
    until(lambda: s("screen").startswith("2 0"))
    s("connect off")                                                                   # REQ-CON-7: leaving cancels it
    seen = [b.notification(STATUS) for _ in range(2)]
    assert seen == [b"joining", b"closed"] and s("screen").startswith("1 0 down") and s("holds slow-password") == "no"


def AC_SET_6_every_setting(s):
    p = s.phone()
    e = extension_client.Settings(p)
    assert e.read() == {"version": "1", "key": "none", "language": "en", "zone": "none"}
    zone = "Example/Zone\n2030-01-01T00:00:00Z 60\n2030-03-31T01:00:00Z 120"
    good = {"time": "2030-01-02T03:04:05Z", "zone": zone, "language": "de", "key": KEY}
    bad = {
        "time": ["", "2030-01-02", "2030-02-30T03:04:05Z", "2030-01-02T03:04:05+01:00", "x" * 490],
        "zone": ["Zone", "Zone\n2030-01-01T00:00:00Z", "Zone\n2030-01-01T00:00:00Z 841", "Zone\n2030-01-01T00:00:00Z -721", "\n2030-01-01T00:00:00Z 0",
                 "Zone\n2030-01-02T00:00:00Z 0\n2030-01-01T00:00:00Z 60", "Zone" + "".join("\n203%d-01-01T00:00:00Z 0" % i for i in range(9))],
        "language": ["fr", "DE", "de\n"],
        "key": ["sk-" + "x" * 16, "sk-" + "x" * 198, "xx-" + "x" * 30, "sk-with a space 0123456789"],
    }
    for name, values in bad.items():
        for value in values:
            assert e.write(name, value) == "invalid", (name, value)
        assert e.write(name, "x" * (501 - len(name) - 1)) == "invalid"
    assert e.read()["zone"] == e.read()["key"] == "none" and s("time") == "unset"        # nothing stored on an error
    for name in ("future", "place", "dashboard"):                                        # the last two: versions until 2026-12-30
        assert e.write(name, "value") == "unknown" and e.write(name, "") == "unknown"
    p.write(EXTENSION, b"zone")
    assert e.answer("zone") == "invalid"
    s("broken on")
    for name in ("zone", "language", "key"):
        assert e.write(name, good[name]) == "failed", name
    s("broken off")
    assert e.read()["language"] == "en"
    for name, value in good.items():
        assert e.write(name, value) == "ok", name
    assert e.read() == {"version": "1", "key": "set", "language": "de", "zone": "set"}
    assert s("time") == "2030-01-02T03:04:05Z" and s("zone") == "60" and s("holds " + KEY) == "yes"
    assert e.write("key", "sk-" + "x" * 197) == "ok"
    s("nettime")
    assert e.write("time", "2035-01-02T03:04:05Z") == "ok" and s("time") == "2030-01-02T03:04:05Z"   # the network's time wins
    for name in ("zone", "language", "key"):
        assert e.write(name, "") == "ok"
    assert e.read() == {"version": "1", "key": "none", "language": "en", "zone": "none"}


def AC_SET_9_the_key_stays_secret(s):
    p, c = s.phone(), s.client()
    e = extension_client.Settings(p)
    p.traffic = b""
    assert e.write("key", KEY) == "ok"
    sent, p.traffic = p.traffic, b""
    assert sent.count(KEY.encode()) == 1                                               # only on the way in
    c.device(), c.notes(), c.check_api_key(), e.read(), p.list(), p.read(STATUS), p.read(NEARBY)
    for traffic in (c.traffic, p.traffic):
        for i in range(len(KEY) - 4):
            assert KEY[i:i + 5].encode() not in traffic or KEY[i:i + 5] == KEY[:5]
    assert c.device()["openai"]["hint"] == KEY[-4:]


def main():
    only = sys.argv[sys.argv.index("--only") + 1] if "--only" in sys.argv else ""
    checks = [(n, f) for n, f in globals().items() if n.split("_")[0] in ("AC", "X", "REQ", "T") and callable(f) and only in n]
    results, begin = {}, time.time()

    def one(name, check):
        started, server, error = time.time(), None, None
        try:
            server = Server()
            check(server)
            server.end()
        except Exception:                              # noqa: BLE001
            error = traceback.format_exc(limit=-3)
            if server:
                server.process.kill()
                error += server.process.stderr.read()[-3000:]
        results[name] = {"passed": error is None, "seconds": round(time.time() - started, 1)}
        if error:
            results[name]["error"] = error

    room = threading.Semaphore(8)

    def limited(name, check):
        with room:
            one(name, check)
    threads = [threading.Thread(target=limited, args=c) for c in checks]
    [t.start() for t in threads], [t.join() for t in threads]
    strict = self_test.run()
    passed = all(r["passed"] for r in results.values()) and strict["right server accepted"] and not strict["wrongly accepted"] and bool(results)
    print(json.dumps({"kind": "simulated", "passed": passed, "seconds": round(time.time() - begin, 1), "wrong servers": strict, "checks": results}, indent=1))
    return 0 if passed else 1


if __name__ == "__main__":
    raise SystemExit(main())
