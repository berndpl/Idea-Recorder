#!/usr/bin/env python3
"""Rules of the source that a compiler does not check. Part of the test command (docs/VALIDATE.md, TEST).

1. Includes point one way: features -> services -> interfaces <- board (docs/ARCHITECTURE.md, rubric Q-03).
2. No ESP-IDF or FreeRTOS header above the board folder and firmware/.
3. Bluetooth: "secure connections only" is never set while devices pair without a code. In NimBLE of ESP-IDF 6.1.1 the
   link would then pair but every protected value would refuse to be read.
4. The diagnostics and the console stay out of the release image: only the files named for the development image have them.
5. No eFuse is written anywhere.
6. Every test and scene that docs/TEST-MAP.md names exists.
7. The start check knows every part that the board reports.
"""
import json, pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
MAY = {                                              # the first folder of a file, and the folders it may include
    "core": {"core"},
    "platform": {"platform", "core"},
    "services": {"services", "platform", "core", "third_party"},
    "app": {"app", "services", "platform", "core"},
    "boards": {"boards", "platform", "core", "third_party"},
    "firmware": {"firmware", "app", "platform"},
}
OURS = {*MAY, "tests", "tools", "third_party"}
bad, files = [], 0
for top, may in MAY.items():
    for path in sorted((ROOT / top).rglob("*")):
        if path.suffix not in (".h", ".cpp", ".c"):
            continue
        files += 1
        name, text = str(path.relative_to(ROOT)), path.read_text()
        for line in re.findall(r'^\s*#\s*(?:include|import)\s*[<"]([^">]+)', re.sub(r"/\*.*?\*/", "", text, flags=re.S), re.M):
            first = line.split("/")[0]
            if {"..", "."} & set(line.split("/")):
                bad.append(f"{name} includes {line}: write the path from the project folder, so that these rules can see it")
            if first in OURS and first not in may and (ROOT / line).exists():
                bad.append(f"{name} includes {line}: {top}/ may use only {', '.join(sorted(may))}")
            if top == "boards" and first == "boards" and line.split("/")[1] != name.split("/")[1]:
                bad.append(f"{name} includes {line}: one board may not use another")
            if (top not in ("boards", "firmware") or name.split("/")[1] in ("sim", "stub") or "/logic/" in name) and re.match(r"(esp_|freertos/|driver/|nvs|soc/|hal/|host/ble|nimble|sdkconfig|sdmmc|lwip/|mbedtls/|psa/)", line):
                bad.append(f"{name} includes {line}: only the board's idf/ folder and firmware/ know the vendor's library")
        code = re.sub(r"//[^\n]*", "", text)
        if re.search(r"sm_sc_only\s*=\s*1", code) and re.search(r"BLE_(SM_IO_CAP_NO_IO|HS_IO_NO_INPUT_OUTPUT)", code):
            bad.append(f"{name}: sm_sc_only with pairing without a code makes the link unusable")
        if re.search(r"esp_efuse_(write|burn|batch|set)\w*|espefuse", code):
            bad.append(f"{name}: writes an eFuse")
        if top in ("firmware", "boards") and "startConsole()" in code and name not in ("firmware/variant_dev.cpp", "boards/waveshare_154/dev_console.cpp"):
            bad.append(f"{name}: starts the console outside the development image")
# 6. docs/TEST-MAP.md names only what exists.
names = "\n".join(p.read_text(errors="replace") for d in ("tests", "tools") for p in sorted((ROOT / d).rglob("*")) if p.suffix in (".cpp", ".py", ".txt") and "__pycache__" not in p.parts)
for name in re.findall(r"`([^`]+)`", "".join(line for line in open(ROOT / "docs/TEST-MAP.md") if re.match(r"\| [A-Z]", line) and "| Id |" not in line)):
    known = f"\n{name}" in names if name.startswith("[") else re.search(rf"\b{re.escape(name)}\b", names) or list(ROOT.glob(name)) or f'"{name}": (' in names
    if not known and "…" not in name and not (ROOT / "tests/scenes" / name).exists() and not name.startswith("git "):
        bad.append(f"docs/TEST-MAP.md: {name} does not exist")
# 7. The start check of tools/device_checks.py waits for every part that the board reports.
reported = re.findall(r'^  step\("([^"]+)"', (ROOT / "boards/waveshare_154/idf/board.cpp").read_text(), re.M)
if reported != json.loads(re.search(r"^START_PARTS = (.+)$", (ROOT / "tools/device_checks.py").read_text(), re.M).group(1)):
    bad.append("tools/device_checks.py: START_PARTS differs from the start report of the board")
for b in bad:
    print("FAIL " + b)
print(f"{files} source files, {len(bad)} broken rules")
sys.exit(1 if bad or files < 100 else 0)
