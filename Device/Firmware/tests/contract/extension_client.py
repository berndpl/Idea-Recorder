"""The extended app's side of the settings extension, written from spec 6.12. Uses ble_client only as the radio."""
import re

NAMES = ("version", "key", "language", "zone")


class Wrong(Exception):
    pass


class Settings:
    def __init__(self, phone, characteristic=0xAF):
        self.phone, self.characteristic = phone, characteristic
        phone.subscribe(characteristic)

    def write(self, name, value):
        """Returns "ok", or the reason of the error."""
        self.phone.write(self.characteristic, name.encode() + b"\n" + (value if isinstance(value, bytes) else value.encode()))
        return self.answer(name)

    def answer(self, name):
        text = self.phone.notification(self.characteristic).decode("utf-8")
        m = re.match(r"^(\S+) (ok|error (invalid|unknown|failed))$", text)
        if not m or m.group(1) != name:
            raise Wrong("unexpected answer to %s: %r" % (name, text))
        return m.group(3) or "ok"

    def read(self):
        """The overview, one `name value` per line (X-EXT-4)."""
        got = {}
        for line in self.phone.read(self.characteristic).decode("utf-8").rstrip("\n").split("\n"):
            name, space, value = line.partition(" ")
            if not space or name in got:
                raise Wrong("damaged line: " + line)
            got[name] = value
        if any(n not in got for n in NAMES) or got["version"] != "1" or got["language"] not in ("en", "de"):
            raise Wrong("incomplete overview: %r" % got)
        if any(got[n] not in ("set", "none") for n in ("key", "zone")):
            raise Wrong("an overview must say set or none: %r" % got)
        return got
