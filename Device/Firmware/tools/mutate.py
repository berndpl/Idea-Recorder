#!/usr/bin/env python3
"""Are the tests able to fail? Changes limits of the spec in copies of the project, one at a time, and runs the tests.

    tools/mutate.py [--seed N] [--count 15] [--only TEXT] [--alarms | --drivers]

--alarms puts an out-of-bounds write, a use after free and a signed overflow into the project's own code instead; each must
be reported by the checks for memory and undefined behavior. --drivers makes mistakes in the drivers instead. Several copies work side by side in out/mutants (ignored by
Git). The project itself is never changed. Exit code 0: every change was noticed.
"""
import argparse, os, pathlib, queue, random, re, shutil, subprocess, sys, threading, time

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from validate import ENV, PY  # noqa: E402

# (name, file, text, changed text). Small steps: the size of a typing mistake.
# Not here, because no test could notice them: the 63 bytes of a Bluetooth command and the 500 of a settings write. The
# longest valid ones have about 40 and 280 bytes, and a longer one is refused either way. Nor the 25 MB of an upload: a part has
# 7.7 MB at most (core/online/split.h), which the compiler checks.
LIMITS = [
    ("hold 320 ms", "core/input/gestures.h", "kHoldMs = 320", "kHoldMs = 330"),
    ("double-tap Select 360 ms", "core/input/gestures.h", "kDoubleSelectMs = 360", "kDoubleSelectMs = 350"),
    ("double-tap Switch 250 ms", "core/input/gestures.h", "kDoubleSwitchMs = 250", "kDoubleSwitchMs = 260"),
    ("both 3 s", "core/input/gestures.h", "kBothMs = 3000", "kBothMs = 2900"),
    ("contact bounce 40 ms", "core/input/gestures.h", "kBounceMs = 40", "kBounceMs = 30"),
    ("radio for 2 h", "app/application.cpp", "lastPress_ >= 2 * 3600 * 1000", "lastPress_ >= 2 * 3600 * 1000 + 20000"),
    ("low battery every 60 s", "app/application.cpp", "kLowMs = 60 * 1000", "kLowMs = 50 * 1000"),
    ("slow readers 20 KB/s", "services/http_server.h", "kCrowdedPerMs = 20", "kCrowdedPerMs = 18"),
    ("stalled readers 5 s when crowded", "services/http_server.h", "kCrowdedStall = 5000", "kCrowdedStall = 6000"),
    ("estimating for an hour", "app/views.cpp", "p.points.front().t < 3600", "p.points.front().t < 3000"),
    ("long lists of Moments", "services/http_server.cpp", "kMomentsBytes = 128 * 1024", "kMomentsBytes = 4096"),
    ("shortest recording 2 s", "core/audio/level.h", "kShortest = 2 * 16000", "kShortest = 2 * 16000 - 800"),
    ("80 ms of sound", "core/audio/level.h", "kLeastLoud = 80 * 16", "kLeastLoud = 90 * 16"),
    ("level -54 dBFS, peak", "core/audio/level.h", "kLoudPeak = 65", "kLoudPeak = 72"),
    ("level -54 dBFS, effective", "core/audio/level.h", "kLoudRms = 46", "kLoudRms = 51"),
    ("longest recording 60 min", "core/audio/moments.h", "kLimitSeconds = 60 * 60", "kLimitSeconds = 59 * 60"),
    ("moments 250 ms apart", "core/audio/moments.h", "kMomentGapMs = 250", "kMomentGapMs = 260"),
    ("10 MB to start", "services/library.cpp", "kStartBytes = 10'000'000", "kStartBytes = 9'500'000"),
    ("safe voltage", "core/power/battery.h", "kSafeRecordingMillivolts = 3500", "kSafeRecordingMillivolts = 3480"),
    ("battery low from 10 %", "core/power/battery.h", "kLowStarts = 10", "kLowStarts = 11"),
    ("battery low until 15 %", "core/power/battery.h", "kLowEnds = 15", "kLowEnds = 14"),
    ("charging rise", "core/power/battery.h", "kChargingRise = 50", "kChargingRise = 55"),
    ("list page of 50", "services/http_server.cpp", "kPage = 50", "kPage = 49"),
    ("stalled reader 15 s", "services/http_server.h", "kStall = 15 * 1000", "kStall = 16 * 1000"),
    ("request within 10 s", "services/http_server.h", "kRequest = 10 * 1000", "kRequest = 11 * 1000"),
    ("5 networks", "core/model/networks.h", "kMaxNetworks = 5", "kMaxNetworks = 6"),
    ("Bluetooth packet 512 bytes", "core/ble/protocol.h", "kMaxPacket = 512", "kMaxPacket = 500"),
    ("no work within 8 s of use", "core/online/retry.h", "kIdleMs = 8'000", "kIdleMs = 7'000"),
    ("one minute between tries", "core/online/retry.h", "kIntervalMs = 60'000", "kIntervalMs = 55'000"),
    ("5 min without network", "core/online/retry.h", "kNoNetworkMs = 5 * 60'000", "kNoNetworkMs = 4 * 60'000"),
    ("3 min per note", "core/online/retry.h", "kBudgetMs = 3 * 60'000", "kBudgetMs = 200'000"),
    ("parts of 180 s", "core/online/split.h", "kPart = 180 * kSecond", "kPart = 181 * kSecond"),
    ("whole up to 240 s", "core/online/split.h", "kWhole = 240 * kSecond", "kWhole = 239 * kSecond"),
    ("cut within 15 s", "core/online/split.h", "kReach = 15 * kSecond", "kReach = 16 * kSecond"),
    ("awake with Connect 5 min", "app/rest.cpp", "kConnectMs = 300 * 1000", "kConnectMs = 310 * 1000"),
    ("awake with a computer 10 min", "app/rest.cpp", "kComputerMs = 600 * 1000", "kComputerMs = 590 * 1000"),
    ("awake while paused 10 min", "app/rest.cpp", "kPauseMs = 600 * 1000", "kPauseMs = 620 * 1000"),
    ("awake for online work 3 min", "app/rest.cpp", "kOnlineMs = 180 * 1000", "kOnlineMs = 190 * 1000"),
    ("Bluetooth stall 8 s", "services/ble_link.h", "kStall = 8 * 1000", "kStall = 9 * 1000"),
    ("radio silence 15 s", "services/radio.cpp", "kStallMs = 15'000", "kStallMs = 16'000"),
    ("full refresh after 8", "services/screen.h", "kLarge = 8", "kLarge = 7"),
    ("full refresh at the latest", "services/screen.h", "kMost = 40", "kMost = 20"),
    ("sync sounds 4 s apart", "core/sound/rules.cpp", "kSyncQuietMs = 4000", "kSyncQuietMs = 3900"),
    ("double-tap Switch, 1 ms less", "core/input/gestures.h", "kDoubleSwitchMs = 250", "kDoubleSwitchMs = 249"),
    ("deaf for 0.5 s", "app/application.cpp", "e.ms >= recordedAt_ + 500", "e.ms >= recordedAt_ + 300"),
    ("Undo for 2 s", "app/application.cpp", "undo_.until = t + 2000", "undo_.until = t + 2200"),
    ("sync failure delay", "app/application.h", "kSyncFailureMs = 10 * 1000", "kSyncFailureMs = 11 * 1000"),
    ("slow reader 30 s", "services/http_server.cpp", "kPatience = 30 * 1000", "kPatience = 35 * 1000"),
    ("radio comes back 3 times", "services/radio.cpp", "kReconnects = 3", "kReconnects = 4"),
    ("time once a day", "services/connection.cpp", "kDay = 24 * 60 * kMinute", "kDay = 25 * 60 * kMinute"),
    ("consent kept", "app/navigation.cpp", "if (change([&](model::Settings& s) { s.consent = c; })) s_.consent = c;", "s_.consent = c;\n  if (false) {}"),
    ("consent and a new key", "app/host.cpp", "  } else if (!board_.store().set(\"key\", value)) {", "  } else if (!change([](model::Settings& s) { s.consent = model::Consent::Unasked; }) || !board_.store().set(\"key\", value)) {"),
]
# Mistakes in the drivers of the reference board, among them all that a reviewer once got past the tests.
DRIVERS = [
    ('panel: SPI 40 MHz', 'boards/waveshare_154/facts.h', 'kPanelHz = 10000000', 'kPanelHz = 40000000'),
    ('panel: SPI mode 3', 'boards/waveshare_154/idf/bus.cpp', 'panel.mode = 0;', 'panel.mode = 3;'),
    ('panel: data and clock pins', 'boards/waveshare_154/idf/bus.cpp', 'spi.mosi_io_num = pin::kPanelOut;', 'spi.mosi_io_num = pin::kPanelClock;'),
    ('panel: banks not brought in line', 'boards/waveshare_154/logic/panel.cpp', '    picture(kOld, bits);\n    picture(kNew, bits);\n  }', '  }'),
    ('sound: master clock 384', 'boards/waveshare_154/idf/audio.cpp', 'I2S_MCLK_MULTIPLE_256;', 'I2S_MCLK_MULTIPLE_384;'),
    ('sound: right microphone', 'boards/waveshare_154/idf/audio.cpp', 'slot_mask = I2S_STD_SLOT_LEFT', 'slot_mask = I2S_STD_SLOT_RIGHT'),
    ('sound: data lines changed over', 'boards/waveshare_154/idf/audio.cpp', 'gpio_num_t(pin::kSoundOut), gpio_num_t(pin::kSoundIn)', 'gpio_num_t(pin::kSoundIn), gpio_num_t(pin::kSoundOut)'),
    ('rails: output before level', 'boards/waveshare_154/logic/rails.cpp', '  bus.level(pin, high);     // level before direction, or the pin shows the old level for a moment (5.1, point 6)\n  bus.output(pin);', '  bus.output(pin);\n  bus.level(pin, high);'),
    ('battery: channel', 'boards/waveshare_154/idf/power.cpp', 'ADC_CHANNEL_3', 'ADC_CHANNEL_4'),
    ('card: clock and command changed over', 'boards/waveshare_154/facts.h', 'kCardClock = 39, kCardData = 40, kCardCommand = 41', 'kCardClock = 41, kCardData = 40, kCardCommand = 39'),
    ('card: 40 MHz', 'boards/waveshare_154/facts.h', 'kCardKhz = 20000', 'kCardKhz = 40000'),
    ('card: no pause between tries', 'boards/waveshare_154/idf/card.cpp', '      if (i) tasks().sleep(20);', '      if (i) tasks().sleep(0);'),
    ('card: copies after a failed read', 'boards/waveshare_154/idf/card.cpp', 'if (e == ESP_OK) std::memcpy', 'if (e != ESP_OK) std::memcpy'),
    ('card: four data lines', 'boards/waveshare_154/idf/card.cpp', 'slot.width = 1;', 'slot.width = 4;'),
    ('buttons: upside down', 'boards/waveshare_154/idf/buttons.cpp', '!gpio_ll_get_level(&GPIO, pin)', 'gpio_ll_get_level(&GPIO, pin)'),
    ('wake: on high', 'boards/waveshare_154/idf/power.cpp', 'ESP_EXT1_WAKEUP_ANY_LOW', 'ESP_EXT1_WAKEUP_ANY_HIGH'),
    ('wake: the upper button', 'boards/waveshare_154/idf/power.cpp', 'wakeup_io(1ULL << pin::kPower', 'wakeup_io(1ULL << pin::kBoot'),
    ('light: upside down', 'boards/waveshare_154/idf/buttons.cpp', 'bus().level(pin::kLed, !on);', 'bus().level(pin::kLed, on);'),
    ('sleep: sound off after the rails', 'boards/waveshare_154/idf/power.cpp', '    endAudio();\n    card().close();\n    panel().sleep();\n    powerDown(bus());', '    card().close();\n    panel().sleep();\n    powerDown(bus());\n    endAudio();'),
    ('clock: address', 'boards/waveshare_154/facts.h', 'kClockAddress = 0x51', 'kClockAddress = 0x50'),
    ('I2C: a stuck bus stays stuck', 'boards/waveshare_154/idf/bus.cpp', 'if (e != ESP_OK) i2c_master_bus_reset(g_i2c);', 'if (false) i2c_master_bus_reset(g_i2c);'),
    ('Bluetooth: always open for pairing', 'boards/waveshare_154/idf/bluetooth.cpp', 'allowed ? 0 : 1;', '0;'),
    ('Bluetooth: commands not encrypted', 'boards/waveshare_154/idf/bluetooth.cpp', 'secureRead | secureNotify, secureWrite, secureNotify,', 'secureRead | secureNotify, write, secureNotify,'),
]
# In code that every run passes through. `volatile` keeps the compiler from seeing it at once.
ALARMS = [
    ("out-of-bounds write", "core/input/gestures.cpp", "heap-buffer-overflow", "volatile int n = 4; auto* p = new volatile int[4]; p[n] = 1; delete[] p;"),
    ("use after free", "core/input/gestures.cpp", "heap-use-after-free", "auto* p = new volatile int(1); delete p; *p = 2;"),
    ("signed overflow", "core/input/gestures.cpp", "signed integer overflow", "volatile int n = 2147483647; n = n + 1;"),
]
# Fast ones first: a change needs only one failing test.
TESTS = [["build-host/tests"], ["build-host/device_tests"], [PY, "tests/online/run.py"], [PY, "tests/contract/run.py", "build-host/contract_server"],
         [PY, "tools/capture.py", "--parts", "3", "--out", "out/journeys", "tests/scenes/journeys.txt", "tests/scenes/gestures.txt"]]
say = threading.Lock()


def copy(n):
    to = ROOT / f"out/mutants/{n}"
    # By content and without times: a file that comes back to its old text must look new, or the compiled mistake of the last
    # run would stay in the copy and every test would "notice" it.
    subprocess.run(["rsync", "-a", "--checksum", "--no-times", "--delete", "--exclude=/.tools", "--exclude=/out", "--exclude=/build-*", "--exclude=/managed_components", "--exclude=/external",
                    f"{ROOT}/", f"{to}/"], check=True)
    return to


DRIVER_TESTS = [["build-host/glue_tests"], ["build-host/tests"]]


def build(at, targets):
    for c in (["cmake", "-G", "Ninja", "-S", "tests", "-B", "build-host"],
              ["ninja", "-C", "build-host", *targets]):
        r = subprocess.run(c, cwd=at, env=ENV, capture_output=True, text=True)
        if r.returncode: return r.stdout[-1500:] + r.stderr[-1500:]


def noticed(at, expect, tests):
    """The first test that fails, or None. With `expect`, only a report that names the error counts."""
    for t in tests:
        try:
            r = subprocess.run(t, cwd=at, env=ENV, capture_output=True, text=True, errors="replace", timeout=240)
        except subprocess.TimeoutExpired:
            return f"{t[-1]} does not end"
        text = r.stdout + r.stderr
        if expect:
            return f"{t[0]}: {expect}, exit code {r.returncode}" if r.returncode and expect in text else None
        if r.returncode:
            names = re.findall(r"^FAIL (\S.*)", text, re.M) or re.findall(r'"(\w+)": \{\s*"passed": false', text) or re.findall(r'"id": "(.+?)", "result": "FAIL"', text)
            return (names[0] if names else text.strip().splitlines()[-1])[:110] + (f" and {len(names) - 1} more" if len(names) > 1 else "")


def main():
    a = argparse.ArgumentParser()
    a.add_argument("--seed", type=int, default=random.randrange(10**6)), a.add_argument("--count", type=int, default=15)
    a.add_argument("--only", default=""), a.add_argument("--alarms", action="store_true"), a.add_argument("--drivers", action="store_true"), a.add_argument("--copies", type=int, default=5)
    a = a.parse_args()
    targets = ["tests", "glue_tests"] if a.drivers else ["tests", "device_tests", "online_driver", "contract_server", "captures"]
    tests = DRIVER_TESTS if a.drivers else TESTS
    if a.alarms:
        todo = []
        for name, file, expect, code in ALARMS:
            old = (ROOT / file).read_text()
            at = re.search(r"^\w[^\n;]*\w+::edge\([^\n;]*\) \{\n", old, re.M)
            todo.append((name, file, at.group(0), at.group(0) + "  { " + code + " }\n", expect))
    elif a.drivers:
        todo = [(*x, None) for x in DRIVERS if a.only in x[0]]
    else:
        todo = [(*x, None) for x in LIMITS if a.only in x[0]]
        random.Random(a.seed).shuffle(todo)
        todo = todo[:a.count]
        print(f"seed {a.seed}, {len(todo)} of {len(LIMITS)} limits", flush=True)
    for name, file, old, _, _ in todo:
        if (ROOT / file).read_text().count(old) not in ((1, 2, 3, 4) if a.drivers else (1,)): sys.exit(f"{name}: '{old}' is not in {file}, or not only once")
    work = queue.Queue()
    for t in todo: work.put(t)
    survived = []

    def worker(n):
        at = copy(n)
        problem = build(at, targets)
        if problem: survived.append("the unchanged copy does not build"), print(problem); return
        if not a.alarms and (wrong := noticed(at, None, tests)):
            survived.append(f"the unchanged copy fails {wrong}"); return
        while True:
            try: name, file, old, new, expect = work.get_nowait()
            except queue.Empty: return
            began, whole = time.time(), (at / file).read_text()
            (at / file).write_text(whole.replace(old, new))
            what = "the build fails" if build(at, targets) else noticed(at, expect, tests)
            (at / file).write_text(whole)
            with say:
                print(f"{'noticed ' if what else 'SURVIVED'} {name}: {what or 'no test failed'} ({time.time() - began:.0f} s)", flush=True)
                if not what: survived.append(name)
            if (a.alarms or a.drivers) and what: assert "build fails" not in what

    workers = [threading.Thread(target=worker, args=(n,)) for n in range(min(a.copies, len(todo)))]
    for w in workers: w.start()
    for w in workers: w.join()
    print(f"{len(todo)} changes, {len(survived)} survived" + (": " + ", ".join(survived) if survived else ""))
    sys.exit(bool(survived) or not work.empty())


if __name__ == "__main__":
    main()
