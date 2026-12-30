"""A strict Bluetooth client for the Recorder, written from spec 5.7. The radio is a local socket, see LINK.md.

It shares nothing with the firmware or with the other clients. Python standard library only.
"""
import queue
import re
import socket
import struct
import threading

NETWORK, STATUS, NEARBY, COMMANDS, REPLIES, EXTENSION = 0xAA, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF
CREATED = re.compile(r"^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ$")


class Wrong(Exception):
    """The other side broke the contract."""


class Refused(Exception):
    """The Recorder answered with an error; the text is its reason."""


class NotPaired(Exception):
    """The link refused an access that needs pairing."""


class Lost(Exception):
    """No packet in time, or the link is gone."""


def need(condition, text):
    if not condition:
        raise Wrong(text)


class Receiver:
    """Collects one reply: exactly one H, D packets in order without gaps, then E (X-BLE-5)."""

    KINDS = ("list", "text", "mp3", "adpcm", "pcm")
    REASONS = ("not found", "changed", "busy", "failed", "not ready", "bad command")

    def __init__(self):
        self.header, self.payload, self.done = None, b"", False

    def feed(self, packet):
        """True once the reply is complete."""
        need(not self.done, "a packet after the end")
        need(0 < len(packet) <= 512, "a packet is empty or longer than 512 bytes")
        letter, rest = packet[:1], packet[1:]
        if letter == b"H":
            need(self.header is None, "a second H")
            fields = rest.decode("ascii").split(" ")
            need(len(fields) == 6 and all(f.isdigit() for f in fields[1:]), "H has not six values")
            need(fields[0] in self.KINDS, "unknown kind " + fields[0])
            self.kind = fields[0]
            self.number, self.bytes, self.samples, self.rate, self.start = map(int, fields[1:])
            need(self.start <= self.bytes, "the start lies behind the end")
            self.header = rest
        elif letter == b"D":
            need(self.header is not None, "D before H")
            need(len(rest) > 4, "an empty D")
            offset = struct.unpack("<I", rest[:4])[0]
            need(offset == self.start + len(self.payload), "D at %d, expected %d" % (offset, self.start + len(self.payload)))
            self.payload += rest[4:]
            need(self.start + len(self.payload) <= self.bytes, "more bytes than announced")
        elif letter == b"E":
            text = rest.decode("utf-8")
            if text != "ok":
                need(text.startswith("error ") and text[6:] in self.REASONS, "unknown end: " + text)
                raise Refused(text[6:])
            if self.header is not None:
                need(self.start + len(self.payload) == self.bytes, "%d bytes arrived, %d were announced" % (len(self.payload), self.bytes - self.start))
            self.done = True
        else:
            raise Wrong("unknown packet %r" % packet[:1])
        return self.done


def recordings(receiver):
    """The lines of a list (X-BLE-6): (number, WAV bytes, creation time or "", has a transcript)."""
    need(receiver.header is not None and receiver.kind == "list", "no list")
    out = []
    lines = receiver.payload.decode("ascii").split("\n")
    need(lines[-1] == "", "the last line of the list is cut")
    for line in lines[:-1]:
        p = line.split(" ")
        need(len(p) == 4 and p[0].isdigit() and p[1].isdigit() and int(p[0]) > 0 and p[3] in "01" and p[3], "damaged line: " + line)
        need(p[2] == "-" or CREATED.match(p[2]), "damaged time: " + line)
        need(int(p[0]) not in [o[0] for o in out[-1:]], "a number repeats")
        out.append((int(p[0]), int(p[1]), "" if p[2] == "-" else p[2], p[3] == "1"))
    need(len({o[0] for o in out}) == len(out), "a number repeats")
    return out


class Phone:
    """One phone or Mac. `identity` is what the Recorder remembers after pairing."""

    def __init__(self, port, identity="phone", mtu=185, timeout=15):
        self.timeout = timeout
        self.socket = socket.create_connection(("127.0.0.1", port), 5)
        self.socket.settimeout(None)
        self.answers = queue.Queue()
        self.notes = {c: queue.Queue() for c in range(NETWORK, EXTENSION + 1)}
        self.trace, self.encrypted, self.mtu, self.closed = [], None, 23, False
        self.name = self.address = None
        self.traffic = b""
        threading.Thread(target=self._receive, daemon=True).start()
        self._send(b"I", identity.encode())
        self._await(b"E")
        if mtu:
            self.set_mtu(mtu)

    def close(self):
        self.closed = True
        try:
            self.socket.shutdown(socket.SHUT_RDWR)
        except OSError:
            pass
        self.socket.close()

    def _send(self, kind, rest):
        self.traffic += rest
        try:
            self.socket.sendall(kind + struct.pack("<H", len(rest)) + rest)
        except OSError:
            raise Lost("the link is gone")

    def _receive(self):
        data = b""
        while True:
            try:
                more = self.socket.recv(65536)
            except OSError:
                more = b""
            if not more:
                self.answers.put((b"!", b""))
                for q in self.notes.values():
                    q.put(None)
                return
            data += more
            while len(data) >= 3 and len(data) >= 3 + struct.unpack("<H", data[1:3])[0]:
                size = struct.unpack("<H", data[1:3])[0]
                kind, rest, data = data[:1], data[3:3 + size], data[3 + size:]
                self.traffic += rest
                if kind == b"N":
                    if len(rest) - 1 > min(512, self.mtu - 3):
                        self.trace.append("too long a notification")
                    self.notes[rest[0]].put(rest[1:])
                elif kind == b"A":
                    self.address, self.name = rest[0], rest[1:].decode()
                elif kind == b"T":
                    self.trace.append(rest.decode() + (" paired" if self.encrypted else " unpaired"))
                else:
                    if kind == b"E":
                        self.encrypted = rest == b"\x01"
                    self.answers.put((kind, rest))

    def _await(self, *kinds):
        while True:
            try:
                kind, rest = self.answers.get(timeout=self.timeout)
            except queue.Empty:
                raise Lost("no answer")
            if kind == b"!":
                self.answers.put((kind, rest))
                raise Lost("the link is gone")
            if kind in kinds:
                return rest

    def pair(self, agree=True):
        """0 paired, 1 refused, 2 failed."""
        self._send(b"P", b"\x01" if agree else b"\x00")
        result = self._await(b"p")[0]
        if result == 0:
            self._await(b"E")
            need(self.encrypted, "paired but not encrypted")
        return result

    def set_mtu(self, mtu):
        self._send(b"M", struct.pack("<H", mtu))
        self.mtu = struct.unpack("<H", self._await(b"m"))[0]

    def freeze(self, on):
        self._send(b"Z", b"\x01" if on else b"\x00")

    @staticmethod
    def _allowed(status):
        if status == 5:
            raise NotPaired()
        need(status == 0, "the link refused it with %d" % status)

    def write(self, characteristic, value):
        self._send(b"W", bytes([characteristic]) + value)
        self._allowed(self._await(b"w")[1])

    def read(self, characteristic):
        self._send(b"R", bytes([characteristic]))
        got = self._await(b"r")
        self._allowed(got[1])
        return got[2:]

    def subscribe(self, characteristic, on=True):
        self._send(b"C", bytes([characteristic, 1 if on else 0]))
        self._allowed(self._await(b"c")[1])

    def notification(self, characteristic, timeout=None):
        try:
            value = self.notes[characteristic].get(timeout=self.timeout if timeout is None else timeout)
        except queue.Empty:
            raise Lost("no notification")
        if value is None:
            raise Lost("the link is gone")
        return value

    # ---- Transfers -----------------------------------------------------------

    def open(self):
        """As the app: check the pairing with a protected read, then listen for replies."""
        self.read(NEARBY)
        self.subscribe(REPLIES)

    def request(self, command, progress=None):
        """One command and its complete reply. `progress` may stop it by returning False."""
        while not self.notes[REPLIES].empty():          # packets of a reply that was given up
            self.notes[REPLIES].get()
        self.write(COMMANDS, command.encode())
        receiver = Receiver()
        while not receiver.feed(self.notification(REPLIES)):
            if progress and progress(receiver) is False:
                return receiver
        return receiver

    def list(self):
        return recordings(self.request("list"))

    def text(self, number):
        r = self.request("text %d" % number)
        need(r.kind == "text" and r.number == number and r.start == 0, "wrong header")
        return r.payload.decode("utf-8")

    def audio(self, number, codec, offset=0, progress=None):
        r = self.request("get %d %d %s" % (number, offset, codec), progress)
        need(r.number == number and r.start == offset and r.kind in (("mp3", "pcm") if codec == "best" else (codec,)), "wrong header")
        return r

    def delete(self, number, created):
        r = self.request("delete %d %s" % (number, created or "-"))
        need(r.header is None, "delete answers with E alone")

    # ---- Wi-Fi setup (X-BLE-3) -------------------------------------------------

    def nearby(self):
        value = self.read(NEARBY)
        need(len(value) <= 512, "too long a list of networks")
        names = value.decode("utf-8").split("\n") if value else []
        need(all(names) and len(set(names)) == len(names), "an empty or doubled name")
        return names

    def join(self, name, password, wait=75):
        """Sends a network and returns every status until the final one."""
        self.write(NETWORK, name.encode() + b"\n" + password.encode())
        seen = []
        while True:
            status = self.notification(STATUS, wait).decode("utf-8")
            need(re.match(r"^(closed|ready|joining|failed|invalid|(saved|joined)( \S+)?)$", status), "unknown status " + status)
            seen.append(status)
            if status.split(" ")[0] in ("closed", "saved", "joined", "failed", "invalid"):
                return seen


class Library:
    """What the app keeps after a Bluetooth pass. extended: the app of 6.12, which asks for `best`."""

    def __init__(self, extended):
        self.extended, self.notes, self.fetched, self.skipped, self.marked = extended, {}, 0, 0, set()

    def sync(self, phone):
        for number, created in sorted(self.marked):
            try:
                phone.delete(number, created)
            except Refused:
                pass
        listed = phone.list()
        have = {(n, c) for n, _, c, _ in listed}
        if self.extended or any(c for _, _, c, _ in listed):         # the listing proves what is gone (X-DEL 4)
            for key in [k for k in self.marked if k not in have]:
                self.notes.pop(key, None)
                self.marked.discard(key)
        for number, size, created, has_text in listed:
            key = (number, created)
            note = self.notes.get(key, {})
            if key in self.marked:
                continue
            if self.extended and has_text and "text" not in note:    # text first (REQ-IDE-9)
                note["text"] = phone.text(number)
                self.fetched += 1
            if "audio" not in note:
                try:
                    note["audio"] = phone.audio(number, "best" if self.extended else "mp3").payload
                    self.fetched += 1
                except Refused as e:
                    if str(e) != "not ready":
                        raise                                        # today's app ends its pass here
                    self.skipped += 1
                    continue
            if has_text and "text" not in note:
                note["text"] = phone.text(number)
                self.fetched += 1
            self.notes[key] = note
        return listed
