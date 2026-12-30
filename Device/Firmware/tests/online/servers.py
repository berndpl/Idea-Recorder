"""Stand-in servers for the online features. Python's standard library only; they listen on 127.0.0.1 alone.

They share no code with the firmware and check requests by the public documentation of each service:
the transcription provider and a radio station.
"""
import http.server
import io
import json
import os
import socket
import struct
import threading
import time
import wave
import zlib

RATE = 16000
# Another address only for checks with a real Recorder in the same network: tools/deploy.py verify --only standin
ADDRESS = os.environ.get("STAND_IN_ADDRESS", "127.0.0.1")


class Server(http.server.ThreadingHTTPServer):
    daemon_threads = True
    block_on_close = False

    def __init__(self, handler, **state):
        super().__init__((ADDRESS, 0), handler)
        self.problems, self.log = [], []
        self.lock = threading.Lock()
        self.__dict__.update(state)
        threading.Thread(target=self.serve_forever, args=(0.02,), daemon=True).start()

    @property
    def port(self):
        return self.server_address[1]

    def handle_error(self, request, client_address):
        pass  # cut connections are part of the tests


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def expect(self, ok, text):
        if not ok:
            self.server.problems.append(text)

    def answer(self, status, body, kind="application/json", chunked=False):
        if not isinstance(body, bytes):
            body = json.dumps(body).encode()
        self.send_response(status)
        self.send_header("Content-Type", kind)
        if chunked:
            self.send_header("Transfer-Encoding", "chunked")
            self.end_headers()
            for at in range(0, len(body), 700):
                part = body[at:at + 700]
                self.wfile.write(b"%x\r\n%s\r\n" % (len(part), part))
            self.wfile.write(b"0\r\n\r\n")
        else:
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

    def cut(self):
        self.close_connection = True
        self.connection.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
        self.connection.close()


# ---- Transcription provider -------------------------------------------------

def form(kind, body):
    """Fields of a multipart form as a list of (name, headers, value)."""
    assert kind.startswith("multipart/form-data; boundary=")
    line = b"--" + kind.split("boundary=")[1].encode()
    pieces = body.split(b"\r\n" + line)
    assert body.startswith(line) and pieces[-1].strip() == b"--", "form is not closed"
    pieces[0] = pieces[0][len(line):]
    fields = []
    for piece in pieces[:-1]:
        head, value = piece[2:].split(b"\r\n\r\n", 1)
        head = head.decode()
        fields.append((head.split('name="')[1].split('"')[0], head, value))
    return fields


class Provider(Handler):
    """`modes` is a list with one entry for each transcription request; afterwards "success" applies.

    success, silence, 401, 429-load, 429-credit, 500, timeout, trickle, cut:<bytes>, cut-reply, model-gone,
    broken, huge. `parts` keeps (first sample, samples, words) of each accepted part.
    """

    # What the provider's documentation listed on 2026-12-23. On purpose not read from the firmware's models.h:
    # any other name gets the provider's answer for a model that does not exist.
    MODELS = {"gpt-transcribe", "gpt-6-luna"}

    def error(self, status, code, kind="invalid_request_error"):
        self.answer(status, {"error": {"message": "invented", "type": kind, "param": None, "code": code}})

    def do_GET(self):
        if self.path.split("/")[-1] not in self.MODELS:
            return self.error(404, "model_not_found")
        self.answer(200, {"id": self.path.split("/")[-1], "object": "model"})

    def do_POST(self):
        s = self.server
        self.expect(self.headers.get("Authorization", "").startswith("Bearer sk-"), "no key")
        length = int(self.headers["Content-Length"])
        audio = self.path == "/v1/audio/transcriptions"
        with s.lock:
            mode = (s.modes.pop(0) if s.modes else "success") if audio else (s.text_modes.pop(0) if s.text_modes else "success")
            s.log.append((self.path, mode))
        if mode.startswith("cut:"):
            self.rfile.read(min(length, int(mode[4:])))
            return self.cut()
        if mode == "401-early":  # answers before the upload has ended
            self.rfile.read(1000)
            self.error(401, "invalid_api_key")
            self.close_connection = True
            return
        body = self.rfile.read(length)
        self.expect(len(body) == length, "short body")
        if mode == "slow":
            time.sleep(1.5)
        if mode == "timeout":
            return time.sleep(6)
        if mode == "401":
            return self.error(401, "invalid_api_key")
        if mode == "429-load":
            return self.error(429, "slow_down", "rate_limit_error")
        if mode == "429-credit":
            return self.error(429, "credit_balance_exhausted", "insufficient_quota")
        if mode == "500":
            return self.answer(500, b"<html>Internal error</html>", "text/html")
        if mode == "model-gone":
            return self.error(404, "model_not_found")
        if mode == "broken":
            return self.answer(200, b'{"text": "unfinished', "application/json")
        if mode == "huge":
            return self.answer(200, b'{"text":"' + b"x" * 3000000 + b'"}')
        if mode == "trickle":
            self.send_response(200)
            self.send_header("Content-Length", "50000")
            self.end_headers()
            try:
                for _ in range(600):
                    self.wfile.write(b" ")
                    time.sleep(0.01)
            except OSError:
                pass
            return
        reply = self.transcribe(body, mode) if audio else self.write(body)
        if mode == "cut-reply":
            self.send_response(200)
            self.send_header("Content-Length", str(len(json.dumps(reply)) + 10))
            self.end_headers()
            self.wfile.write(json.dumps(reply).encode())
            return self.cut()
        if reply:
            self.answer(200, reply, chunked=s.chunked)

    def transcribe(self, body, mode):
        s = self.server
        fields = form(self.headers["Content-Type"], body)
        names = [f[0] for f in fields]
        values = {f[0]: f[2] for f in fields}
        self.expect(set(names) <= {"model", "response_format", "languages[]", "file"}, "unknown form field")
        if values["model"].decode() not in self.MODELS:
            return self.error(404, "model_not_found")
        self.expect([f[2] for f in fields if f[0] == "languages[]"] == [b"en", b"de", b"ja"], "language hints")
        self.expect(values["response_format"] == b"json", "reply form")
        sound = values["file"]
        self.expect(len(sound) <= 25_000_000, "file above the limit")
        with wave.open(io.BytesIO(sound)) as w:  # refuses anything but a complete file
            self.expect((w.getnchannels(), w.getsampwidth(), w.getframerate()) == (1, 2, RATE), "sound format")
            data = w.readframes(w.getnframes())
            self.expect(len(data) == w.getnframes() * 2 and len(sound) == 44 + len(data), "length in the header")
        count = len(data) // 2
        if s.sentence:  # for the simulator, whose invented sound holds no words
            return {"text": "" if mode == "silence" else s.sentence, "languages": [{"code": "en"}]}
        with s.lock:
            start = s.position
            words = []
            # The recording says at which sample each second must begin; the parts must continue it exactly.
            for second in range(-(-start // RATE), (start + count - 24) // RATE + 1):
                at = second * RATE - start
                bits = struct.unpack_from("<24h", data, at * 2)
                if all(abs(b) == 20000 for b in bits):
                    words.append(sum(1 << i for i, b in enumerate(bits) if b > 0))
                else:
                    s.problems.append("no mark at second %d" % second)
            # 100 ms before the cut and after the cut before it: within the pauses of 300 ms.
            edge = struct.unpack("<1600h", data[-3200:]) if count > 3200 else ()
            if start and count > 3200:
                edge += struct.unpack("<1600h", data[:3200])
            quiet = max(map(abs, edge), default=0) < 100
            s.parts.append((start, count, quiet))
            if mode != "cut-reply":
                s.position += count
                s.crc = zlib.crc32(data, s.crc)
        if mode == "silence":
            return {"text": "", "languages": []}
        return {"text": " ".join("s%d" % w for w in words), "languages": [{"code": "en"}], "usage": {"type": "duration", "seconds": count // RATE}}

    def write(self, body):
        s = self.server
        r = json.loads(body)
        self.expect(self.path == "/v1/responses", "unknown path " + self.path)
        if r["model"] not in self.MODELS:
            return self.error(404, "model_not_found")
        s.text_model = r["model"]
        self.expect(r.get("store") is False, "the provider was not asked to keep nothing")
        self.expect(set(r) == {"model", "store", "reasoning", "max_output_tokens", "instructions", "input", "text"}, "unknown member")
        want = r["text"]["format"]
        self.expect(want["type"] == "json_schema" and want["strict"] is True, "form of the reply")
        self.strict(want["schema"])
        text = r["input"][0]["content"]
        s.sent.append((want["name"], text))
        if want["name"] == "formatted":
            out = {"markdown": "# Invented\n\n" + text}
        else:
            out = {"title": "Invented title", "topic": "Tests", "takeaways": ["One"], "mindMapCenter": "Test", "mindMapBranches": ["A", "B"],
                   "visualMark": {"version": 1, "metaphor": "bell", "strokes": [{"width": 3, "points": [30, 30, 90, 150]}], "dots": []},
                   "actions": {"category": "tasks", "tasks": [{"title": "Try", "detail": ""}], "groceries": [], "places": [], "writing": None, "meeting": None},
                   "reflection": {"opening": "O", "insight": "I", "question": "Q?", "nextSteps": []}}
        return {"id": "resp_1", "object": "response", "status": "completed", "error": None, "incomplete_details": None,
                "output": [{"type": "reasoning", "summary": []},
                           {"type": "message", "role": "assistant", "content": [{"type": "output_text", "text": json.dumps(out), "annotations": []}]}],
                "usage": {"input_tokens": 1000, "output_tokens": 500, "total_tokens": 1500}}

    def strict(self, node):
        """The rules of the provider's strict mode: every object closed, every property required."""
        if isinstance(node, list):
            for n in node:
                self.strict(n)
        elif isinstance(node, dict):
            if node.get("type") == "object":
                self.expect(node.get("additionalProperties") is False and set(node["required"]) == set(node["properties"]), "schema is not strict")
            self.expect(not {"allOf", "not", "if", "then", "else"} & set(node), "schema keyword")
            for n in node.values():
                self.strict(n)


def provider(modes=(), text_modes=(), chunked=False, sentence=""):
    return Server(Provider, sentence=sentence, modes=list(modes), text_modes=list(text_modes), chunked=chunked, position=0, crc=0, parts=[], sent=[])


# ---- Radio ------------------------------------------------------------------

class Radio(Handler):
    def do_GET(self):
        s = self.server
        s.log.append(self.path)
        if self.path != "/live":
            self.send_response(302)
            self.send_header("Location", "https://node.test/live")
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        if s.served and not s.again:
            return self.answer(503, b"", "text/plain")
        s.served = True
        self.expect(self.headers.get("Icy-MetaData") == "1", "titles were not asked for")
        gap, sound, out = 8192, s.sound * s.seconds, b""
        for i, at in enumerate(range(0, len(sound), gap)):
            out += sound[at:at + gap]
            title = ("StreamTitle='Invented song %d';" % (i // 4)).encode() if i % 4 == 0 else b""
            title += b"\0" * (-len(title) % 16)
            if len(sound[at:at + gap]) == gap:
                out += bytes([len(title) // 16]) + title
        self.wfile.write(b"ICY 200 OK\r\nContent-Type: audio/mpeg\r\nicy-name: Invented\r\nicy-metaint: 8192\r\n\r\n" + out)
        if s.stalls: self.wfile.flush(), time.sleep(90)  # silent, but still connected
        self.close_connection = True


def radio(sound, seconds, again=False, stalls=False):
    return Server(Radio, sound=sound, seconds=seconds, served=False, again=again, stalls=stalls)
