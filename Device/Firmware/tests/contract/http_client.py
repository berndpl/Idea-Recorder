"""A strict HTTP client for the Recorder, written from spec 5.3 to 5.6 and as strict as the Ideas app.

It shares nothing with the firmware. Anything the app would reject raises Wrong. Python standard library only.
"""
import json
import re
import socket
import time


class Wrong(Exception):
    """The other side broke the contract."""


class Status(Exception):
    """A proper answer that is not a success."""

    def __init__(self, code, text, headers):
        super().__init__("%d %s" % (code, text))
        self.code, self.text, self.headers = code, text, headers


def need(condition, text):
    if not condition:
        raise Wrong(text)


CREATED = re.compile(r"^\d{4}-(0[1-9]|1[0-2])-(0[1-9]|[12]\d|3[01])T([01]\d|2[0-3]):[0-5]\d:[0-5]\dZ$")
SCREENSHOT = re.compile(r"^screenshot-[0-9]{4,20}(-[a-z0-9]+)*\.png$")
CATEGORIES = ("tasks", "groceries", "places", "writing", "meeting", "idea")
KEY_STATES = ("unknown", "working", "invalid", "nocredit", "ratelimited")


class Shape:
    """Checks the members of one JSON object by type. bool is not a number here, as in Swift."""

    def __init__(self, value, where):
        need(isinstance(value, dict), where + " is not an object")
        self.value, self.where = value, where

    def _get(self, name, required):
        need(name in self.value or not required, "%s.%s is missing" % (self.where, name))
        return self.value.get(name)

    def _typed(self, name, kinds, required, word):
        v = self._get(name, required)
        if name in self.value:
            need(isinstance(v, kinds) and (kinds is bool or not isinstance(v, bool)), "%s.%s is not a %s" % (self.where, name, word))
        return v

    def text(self, name, required=True):
        return self._typed(name, str, required, "string")

    def whole(self, name, required=True):
        return self._typed(name, int, required, "whole number")

    def number(self, name, required=True):
        return self._typed(name, (int, float), required, "number")

    def flag(self, name, required=True):
        return self._typed(name, bool, required, "boolean")

    def texts(self, name):
        v = self._typed(name, list, True, "list")
        need(all(isinstance(x, str) for x in v), "%s.%s has an item that is not a string" % (self.where, name))
        return v

    def items(self, name, check):
        for i, x in enumerate(self._typed(name, list, True, "list")):
            check(Shape(x, "%s.%s[%d]" % (self.where, name, i)))

    def part(self, name, check, required=False):
        self._get(name, required)
        if name in self.value:
            check(Shape(self.value[name], self.where + "." + name))


def check_mark(m):
    need(m.whole("version") == 1, "visualMark.version is not 1")
    metaphor = m.text("metaphor")
    need(metaphor.strip() and len(metaphor.encode()) <= 120, "visualMark.metaphor is empty or too long")

    def stroke(s):
        need(s.whole("width") == 3, "a stroke is not 3 wide")
        points = s.value.get("points")
        need(isinstance(points, list) and 4 <= len(points) <= 14 and len(points) % 2 == 0, "a stroke has a wrong number of points")
        need(all(type(p) is int and 14 <= p <= 186 for p in points), "a stroke leaves the canvas")

    def dot(d):
        need(19 <= d.whole("x") <= 181 and 19 <= d.whole("y") <= 181 and 3 <= d.whole("radius") <= 7, "a dot is outside its limits")

    m.items("strokes", stroke)
    m.items("dots", dot)
    need(1 <= len(m.value["strokes"]) <= 3 and len(m.value["dots"]) <= 4, "wrong number of strokes or dots")


def check_insights(i):
    for name in ("title", "topic", "mindMapCenter", "madeBy"):
        i.text(name)
    i.texts("takeaways")
    i.texts("mindMapBranches")
    i.number("estimatedCostUSD", False)
    i.part("visualMark", check_mark)

    def pair(first, second):
        return lambda x: (x.text(first), x.text(second))

    def actions(a):
        need(a.text("category") in CATEGORIES, "unknown category")
        a.items("tasks", pair("title", "detail"))
        a.items("groceries", pair("title", "detail"))
        a.items("places", pair("name", "query"))
        a.part("writing", lambda w: [w.text(n) for n in ("kind", "title", "audience", "draft")] + w.texts("keyPoints"))
        a.part("meeting", lambda m: [m.text(n) for n in ("topic", "when")] + [m.texts(n) for n in ("attendees", "agenda", "questions")])

    def reflection(r):
        for name in ("opening", "insight", "question"):
            r.text(name)
        r.texts("nextSteps")
        r.text("perspective", False)
        r.text("madeBy", False)
        r.number("estimatedCostUSD", False)

    i.part("actions", actions)
    i.part("reflection", reflection)


def check_note(value, where):
    n = Shape(value, where)
    need(n.whole("num") > 0, where + ".num is not positive")
    n.flag("hasText")
    created = n.text("createdUtc")
    need(created == "" or CREATED.match(created), where + ".createdUtc is not a UTC time")
    n.text("model", False)
    n.text("languages", False)
    n.flag("makesInsights", False)
    n.flag("noSpeech", False)
    n.part("insights", check_insights)
    n.part("markdown", lambda m: (m.text("model", False), m.number("estimatedCostUSD", False), m.text("skipped", False), m.flag("translated", False)))


def check_key(k):
    if k.flag("configured"):
        hint = k.text("hint", False)
        need(hint is None or len(hint) <= 4, "the key hint shows more than four characters")
    status = k.text("status", False)
    need(status is None or status in KEY_STATES, "unknown key status")
    k.number("checked", False)
    k.flag("checking", False)


def escape(text):
    """Everything but unreserved characters, as the app does."""
    return "".join(chr(b) if chr(b).isalnum() and b < 128 or chr(b) in "-._~" else "%%%02X" % b for b in text.encode())


class Client:
    def __init__(self, port, host="127.0.0.1", wait=2.0):
        self.host, self.port, self.wait = host, port, wait   # wait: between tries of the list; the app uses 2 s
        self.traffic = b""                                   # everything received and sent, to search for secrets

    # ---- One exchange ------------------------------------------------------

    def raw(self, data, timeout=10, keep_open=False):
        """Sends bytes as they are and returns all bytes of the answer."""
        with socket.create_connection((self.host, self.port), timeout) as s:
            s.settimeout(timeout)
            s.sendall(data)
            got = b""
            while True:
                try:
                    more = s.recv(65536)
                except ConnectionResetError:
                    break
                if not more:
                    return got
                got += more
            return got

    def exchange(self, method, target, form=None, headers=(), timeout=10, pause=30):
        body = b"" if form is None else "&".join("%s=%s" % (escape(k), escape(v)) for k, v in sorted(form.items())).encode()
        lines = ["%s %s HTTP/1.1" % (method, target), "Host: %s:%d" % (self.host, self.port), "Accept: */*"]
        if method == "POST":
            lines += ["Content-Type: application/x-www-form-urlencoded", "Content-Length: %d" % len(body)]
        lines += list(headers)
        data = "\r\n".join(lines).encode() + b"\r\n\r\n" + body
        self.traffic += data
        try:
            with socket.create_connection((self.host, self.port), timeout) as s:
                s.settimeout(timeout)
                s.sendall(data)
                reply = self._reply(s, pause)
        except socket.timeout:
            raise Wrong("no answer in time")
        except OSError as e:
            raise Wrong("connection: %s" % e)
        return reply

    def _reply(self, s, pause):
        got = b""
        while b"\r\n\r\n" not in got:
            more = s.recv(65536)
            need(more, "the connection ended before the header did")
            got += more
        head, _, body = got.partition(b"\r\n\r\n")
        lines = head.decode("ascii").split("\r\n")
        first = re.match(r"^HTTP/1\.1 (\d{3})( .*)?$", lines[0])
        need(first, "no HTTP/1.1 status line")
        headers = {}
        for line in lines[1:]:
            name, colon, value = line.partition(":")
            need(colon and name.lower() not in headers, "damaged header: " + line)
            headers[name.lower()] = value.strip()
        need("transfer-encoding" not in headers, "no length is announced")
        need(re.match(r"^\d+$", headers.get("content-length", "")), "Content-Length is missing or not a number")
        length = int(headers["content-length"])
        s.settimeout(pause)
        while len(body) < length:
            more = s.recv(65536)
            need(more, "the body has %d bytes, %d were announced" % (len(body), length))
            body += more
        need(len(body) == length, "more bytes than announced")
        self.traffic += head + body[:4096]
        return int(first.group(1)), headers, body

    def success(self, method, target, kind, form=None, timeout=10):
        code, headers, body = self.exchange(method, target, form, timeout=timeout)
        mime = headers.get("content-type", "").split(";")[0].strip().lower()
        if code != 200:
            need(code >= 400, "status %d; only exactly 200 is a success, and redirects are not followed" % code)
            text = body.decode("utf-8")
            need(mime == "text/plain" and 0 < len(text) < 200 and "\n" not in text and "<" not in text, "an error is not a short plain sentence")
            raise Status(code, text, headers)
        need(mime == kind, "media type %s instead of %s" % (mime, kind))
        return body

    def data(self, method, target, form=None, timeout=10):
        try:
            return json.loads(self.success(method, target, "application/json", form, timeout).decode("utf-8"))
        except ValueError as e:
            raise Wrong("no valid JSON: %s" % e)

    # ---- Reading -------------------------------------------------------------

    def notes(self, page=50, between=None):
        """The whole list, page by page, with every rule of X-READ-1. `between` runs after each page."""
        notes, numbers, total = [], set(), None
        while total is None or len(notes) < total:
            for attempt in range(3):
                try:
                    got = self.data("GET", "/api/notes?offset=%d&limit=%d" % (len(notes), page), timeout=60)
                    break
                except Status as e:
                    if e.code != 503 or attempt == 2:
                        raise
                    time.sleep(self.wait)
            p = Shape(got, "page")
            need(p.whole("offset") == len(notes), "offset does not repeat the request")
            need(p.whole("total") >= 0 and total in (None, p.value["total"]), "total changed during a pass")
            total = p.value["total"]
            need(isinstance(got.get("items"), list) and len(got["items"]) == min(page, total - len(notes)), "wrong number of notes on a page")
            for i, n in enumerate(got["items"]):
                check_note(n, "items[%d]" % i)
                need(n["num"] not in numbers, "number %d repeats" % n["num"])
                need(not notes or n["num"] < notes[-1]["num"], "not newest first")
                numbers.add(n["num"])
                notes.append(n)
            if between:
                between()
        return notes

    def file(self, route, kind, start=None):
        for attempt in range(7):
            try:
                body = self.success("GET", route, kind)
                break
            except Status as e:
                if e.code != 503 or attempt == 6:
                    raise
                time.sleep(min(max(float(e.headers.get("retry-after", 5)), 1), 10))
        need(start is None or start(body), "the file does not begin as its type must")
        return body

    def text(self, number):
        return self.file("/txt?num=%d" % number, "text/plain").decode("utf-8")

    def markdown(self, number):
        return self.file("/md?num=%d" % number, "text/markdown").decode("utf-8")

    def wav(self, number):
        return self.file("/wav?num=%d" % number, "audio/wav", lambda b: b[:4] == b"RIFF" and b[8:12] == b"WAVE")

    def mp3(self, number):
        return self.file("/mp3?num=%d" % number, "audio/mpeg", lambda b: b[:3] == b"ID3" or (b[0] == 0xFF and b[1] & 0xE0 == 0xE0))

    def screenshots(self):
        got = Shape(self.data("GET", "/api/screenshots"), "screenshots")
        got.items("items", lambda s: (need(SCREENSHOT.match(s.text("name")) and len(s.value["name"]) <= 63, "wrong screenshot name"), need(s.whole("size") > 0, "empty screenshot")))
        return got.value["items"]

    def screenshot(self, name):
        return self.file("/screenshot?name=" + escape(name), "image/png", lambda b: b[:8] == b"\x89PNG\r\n\x1a\n")

    def device(self):
        d = Shape(self.data("GET", "/api/device"), "device")
        need(d.text("name"), "the device has no name")

        def storage(s):
            need(0 <= s.whole("used") <= s.whole("total"), "more used than there is")
            for name in ("card", "audio", "generated", "screenshots", "other"):
                s.whole(name, False)
            s.part("parts", lambda p: [p.whole(name) for name in p.value])

        d.part("storage", storage, True)
        d.part("wifi", lambda w: (w.texts("saved"), w.text("ssid", False), w.whole("rssi", False), w.text("ip", False),
                                  need(not set(w.value) - {"saved", "ssid", "rssi", "ip"}, "unexpected Wi-Fi details")), True)
        battery = d.whole("battery", False)
        need(battery is None or 0 <= battery <= 100, "battery is not a percentage")
        d.part("radio", lambda r: need(0 <= r.whole("station") < len(r.texts("stations")), "the station is not in the list"))
        d.part("reflection", lambda r: r.text("perspective"))
        d.part("openai", check_key)
        return d.value

    # ---- Changes ---------------------------------------------------------------

    def radio(self, station):
        need(self.data("POST", "/api/radio?station=%s" % station) == {"station": station}, "wrong reply")

    def reflection(self, perspective):
        need(self.data("POST", "/api/reflection?perspective=" + escape(perspective)) == {"perspective": perspective}, "wrong reply")

    def _saved(self, route, form):
        got = Shape(self.data("POST", route, form), "reply")
        need(set(got.value) == {"saved"}, "wrong reply")
        return got.texts("saved")

    def save_wifi(self, name, password):
        return self._saved("/api/wifi", {"ssid": name, "password": password})

    def remove_wifi(self, name):
        return self._saved("/api/wifi/remove", {"ssid": name})

    def _key(self, route, form):
        got = self.data("POST", route, form)
        check_key(Shape(got, "openai"))
        return got

    def save_key(self, key):
        return self._key("/api/openai-key", {"key": key})

    def remove_key(self):
        return self._key("/api/openai-key/remove", {})

    def check_api_key(self):
        """As the app does it: ask for a check, then read once a second for up to 15 s."""
        self._key("/api/openai-key/check", {})
        for _ in range(15):
            state = self.device()["openai"]
            if not state.get("checking"):
                return state["status"]
            time.sleep(1)
        raise Wrong("checking did not end within 15 s")


class Library:
    """What the app keeps, by the pair of number and creation time (X-ID). Counts what it fetches."""

    def __init__(self):
        self.notes, self.fetched, self.shots = {}, 0, {}

    def sync(self, client):
        listed = client.notes()
        for n in listed:
            key = (n["num"], n["createdUtc"])
            have = self.notes.setdefault(key, {})
            if n["hasText"] and ("text" not in have or n.get("insights") != have.get("insights")):
                have["text"] = client.text(n["num"])
                self.fetched += 1
            if "markdown" in n and "skipped" not in n["markdown"] and "markdown" not in have:
                have["markdown"] = client.markdown(n["num"])
                self.fetched += 1
            have["insights"] = n.get("insights")
        client.device()
        for s in client.screenshots():
            if (s["name"], s["size"]) not in self.shots:
                self.shots[(s["name"], s["size"])] = client.screenshot(s["name"])
                self.fetched += 1
        for number, created in [(n["num"], n["createdUtc"]) for n in listed]:
            have = self.notes[(number, created)]
            for kind, get in (("mp3", client.mp3), ("wav", client.wav)):
                if kind not in have:
                    try:
                        have[kind] = get(number)
                        self.fetched += 1
                    except Status as e:
                        if e.code != 404:
                            raise
                        have[kind] = None
        return [(n["num"], n["createdUtc"]) for n in listed]
