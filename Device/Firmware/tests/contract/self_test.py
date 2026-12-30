"""Proves that the clients are strict: deliberately wrong servers must all be refused, and a right one accepted."""
import json
import socket
import struct
import threading

import ble_client
import extension_client
import http_client


def note(num, **more):
    n = {"num": num, "hasText": True, "createdUtc": "2030-01-02T03:%02d:05Z" % num}
    n.update(more)
    return n


INSIGHTS = {"title": "T", "topic": "", "mindMapCenter": "", "madeBy": "m", "takeaways": [], "mindMapBranches": []}
MARK = {"version": 1, "metaphor": "A cup", "strokes": [{"width": 3, "points": [14, 14, 186, 186]}], "dots": []}


def page(notes, total=None, offset=0):
    return json.dumps({"total": len(notes) if total is None else total, "offset": offset, "limit": 50, "items": notes}).encode()


def answer(body, status="200 OK", kind="application/json", length=None, extra=""):
    size = "" if length == "none" else "Content-Length: %d\r\n" % (len(body) if length is None else length)
    return ("HTTP/1.1 %s\r\nContent-Type: %s\r\n%s%sConnection: close\r\n\r\n" % (status, kind, size, extra)).encode() + body


GOOD = page([note(9, insights=dict(INSIGHTS, visualMark=MARK)), note(4)])


def with_insights(**change):
    return page([note(9, insights=dict(INSIGHTS, **change))])


def without(name):
    return page([note(9, insights={k: v for k, v in INSIGHTS.items() if k != name})])


LIST = {
    "no Content-Length": answer(GOOD, length="none"),
    "short body": answer(GOOD, length=len(GOOD) + 5),
    "longer body": answer(GOOD, length=len(GOOD) - 5),
    "chunked body": answer(b"5\r\nhello\r\n0\r\n\r\n", length="none", extra="Transfer-Encoding: chunked\r\n"),
    "redirect": answer(b"", status="302 Found", extra="Location: /other\r\n"),
    "201 instead of 200": answer(GOOD, status="201 Created"),
    "wrong media type": answer(GOOD, kind="text/html"),
    "number as text": answer(page([dict(note(9), num="9")])),
    "yes as 1": answer(page([dict(note(9), hasText=1)])),
    "missing hasText": answer(page([{"num": 9, "createdUtc": ""}])),
    "missing createdUtc": answer(page([{"num": 9, "hasText": True}])),
    "local time": answer(page([dict(note(9), createdUtc="2030-01-02T03:04:05+01:00")])),
    "null for an optional member": answer(page([note(9, model=None)])),
    "total too large": answer(page([note(9)], total=2)),
    "total too small": answer(page([note(9), note(4)], total=1)),
    "wrong offset": answer(page([note(9)], offset=1)),
    "repeated number": answer(page([note(9), note(9)])),
    "wrong order": answer(page([note(4), note(9)])),
    "number zero": answer(page([dict(note(9), num=0)])),
    "insights without title": answer(without("title")),
    "takeaways as text": answer(with_insights(takeaways="one")),
    "cost as text": answer(with_insights(estimatedCostUSD="0.1")),
    "drawing outside the canvas": answer(with_insights(visualMark=dict(MARK, strokes=[{"width": 3, "points": [13, 14, 20, 20]}]))),
    "drawing without dots": answer(with_insights(visualMark={k: v for k, v in MARK.items() if k != "dots"})),
    "unknown category": answer(with_insights(actions={"category": "other", "tasks": [], "groceries": [], "places": []})),
    "place with title and detail": answer(with_insights(actions={"category": "places", "tasks": [], "groceries": [], "places": [{"title": "a", "detail": "b"}]})),
    "cut JSON": answer(GOOD[:-1]),
    "web page as error": answer(b"<html>no</html>", status="500 Oops", kind="text/html"),
}


def h(kind="text", number=7, size=6, start=0):
    return ("H%s %d %d 0 0 %d" % (kind, number, size, start)).encode()


def d(offset, data):
    return b"D" + struct.pack("<I", offset) + data


REPLY = {
    "gap in D packets": [h(), d(0, b"abc"), d(4, b"ef"), b"Eok"],
    "D packets in the wrong order": [h(), d(3, b"def"), d(0, b"abc"), b"Eok"],
    "doubled D": [h(), d(0, b"abc"), d(0, b"abc"), b"Eok"],
    "second H": [h(), d(0, b"abc"), h(), d(3, b"def"), b"Eok"],
    "missing E": [h(), d(0, b"abcdef")],
    "end before all bytes": [h(), d(0, b"abc"), b"Eok"],
    "more bytes than announced": [h(), d(0, b"abcdefg"), b"Eok"],
    "D before H": [d(0, b"abcdef"), b"Eok"],
    "H with five values": [b"Htext 7 6 0 0", d(0, b"abcdef"), b"Eok"],
    "unknown kind": [h("wav"), d(0, b"abcdef"), b"Eok"],
    "E with a space": [h(), d(0, b"abcdef"), b"E ok"],
    "unknown reason": [b"Eerror tired"],
    "packet of 513 bytes": [h(size=508), d(0, b"x" * 508), b"Eok"],
    "offset from the start of the reply": [h(size=6, start=3), d(0, b"def"), b"Eok"],
    "unknown letter": [b"Xok"],
}


def serve_once(reply):
    """One wrong HTTP server; returns its port."""
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    s.listen(4)

    def run():
        while True:
            try:
                c, _ = s.accept()
            except OSError:
                return
            c.recv(65536)
            c.sendall(reply)
            c.close()

    threading.Thread(target=run, daemon=True).start()
    return s


def collect(packets):
    r = ble_client.Receiver()
    for p in packets:
        if r.feed(p):
            break
    else:
        raise ble_client.Wrong("no end")       # a real link reports this after 15 s of silence
    return r


def run():
    refused, accepted = [], []

    def expect(name, wrong, call):
        try:
            call()
        except wrong:
            refused.append(name)
        else:
            accepted.append(name)

    def notes(reply):
        s = serve_once(reply)
        try:
            return http_client.Client(s.getsockname()[1], wait=0).notes()
        finally:
            s.close()

    for name, reply in LIST.items():
        expect("http: " + name, http_client.Wrong, lambda: notes(reply))
    for name, packets in REPLY.items():
        expect("ble: " + name, ble_client.Wrong, lambda: collect(packets))

    class Radio:
        def __init__(self, reply, value=b""):
            self.reply, self.value = reply, value

        def subscribe(self, c): pass
        def write(self, c, v): pass
        def read(self, c): return self.value
        def notification(self, c): return self.reply

    for reply in (b"zone  ok", b"place ok", b"zone error tired", b"ok"):
        expect("extension: answer %r" % reply, extension_client.Wrong, lambda: extension_client.Settings(Radio(reply)).write("zone", "x"))
    for value in (b"version 1\n", b"version 1\nkey sk-example-0123456789\nlanguage en\nzone set\n"):
        expect("extension: overview %r" % value[:14], extension_client.Wrong, lambda: extension_client.Settings(Radio(b"", value)).read())

    # The same clients accept the right thing, or refusing would prove nothing.
    right = len(notes(answer(GOOD))) == 2 and collect([h(), d(0, b"abc"), d(3, b"def"), b"Eok"]).payload == b"abcdef" \
        and collect([h(size=6, start=3), d(3, b"def"), b"Eok"]).payload == b"def"
    return {"refused": len(refused), "wrongly accepted": accepted, "right server accepted": right}


if __name__ == "__main__":
    result = run()
    print(json.dumps(result, indent=1))
    raise SystemExit(0 if result["right server accepted"] and not result["wrongly accepted"] and result["refused"] >= 12 else 1)
