#!/usr/bin/env python3
"""The Recorder's performance over time.

    tools/performance.py                      writes the page out/performance.html from the history
    tools/performance.py add <report folder>  adds a full check that is not in the history yet (tools/deploy.py verify does it by itself)

The history is docs/performance.jsonl: one line per check of a real Recorder ("short": fewer presses, 3 times each), kept in Git because out/ is not. The first
line holds the old firmware, measured with the same bench.py. No note content, network name or device address is stored.

Choices:
- Times are the Recorder's own (bench.py "ink": button to finished screen). The "seen" times also contain the way of one
  picture over USB, so they change when the test console changes. The check itself still judges "seen", as rubric P-01 asks.
- Medians are compared, never the slowest press: every few presses the screen refreshes fully, by design, and takes a second longer.
- A value is compared with the best of the last 5 good checks, not only with the last one. Otherwise many small
  steps would add up unseen. A slowdown accepted on purpose stops warning after 5 checks.
- A warning does not stop an installation: only the limits of the check do. Whether a slowdown is worth it is a decision.
"""
import html, json, pathlib, subprocess, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
HISTORY, PAGE = ROOT / "docs/performance.jsonl", ROOT / "out/performance.html"
RECENT = 5
PRESSES = {
    "home_focus_newest": "Home: go to the newest note", "home_row_next": "Home: next row", "home_page_next": "Home: next page",
    "open_settings": "Open Settings (hold)", "note_open_visual": "Open the newest note", "note_visual_to_text": "From the drawing to the text",
    "note_page_turn": "Turn a page", "note_open_actions": "Open actions", "actions_next": "Next action", "actions_back": "Close actions",
    "note_go_home": "Back to Home (hold)", "details_open_reader": "Open a section of Details", "settings_row_next": "Settings: next row",
    "settings_open_battery": "Open Battery", "settings_open_storage": "Open Storage", "settings_open_sleep": "Open Sleep"}
# value: name, unit, whether more is better, and the smallest change that counts: a fixed amount and a share, whichever is more.
# On the first Recorder medians of 10 presses lay within 5 ms of their fastest press; free memory of the same image differed by 200 bytes.
OTHER = {
    "memory_free": ("Free internal memory", "bytes", True, 4096, 0), "memory_lowest": ("Free internal memory, lowest", "bytes", True, 4096, 0),
    "memory_fixed": ("Fixed internal memory, release image", "bytes", False, 1024, 0), "image": ("Release image", "bytes", False, 32768, 0),
    "wav_rate": ("Recording over Wi-Fi", "KiB/s", True, 0, 0.25)}         # one download, and the air is shared: only large changes count
VALUES = {**{f"press.{k}": (n, "ms", False, 30, 0.04) for k, n in PRESSES.items()}, **OTHER}


def load(path):
    return [json.loads(x) for x in path.read_text().splitlines() if x.strip()] if path.exists() else []


def presses(bench):
    """Medians of a result of bench.py. A press that was skipped or missed even once is left out: it was not measured the same way."""
    out = {}
    for name, x in bench["interactions"].items():
        ink = x.get("ink_ms") or {}
        if ink.get("n") and not x.get("missed") and not x.get("skipped"):
            out[f"press.{name}"] = ink["median"]
    return out


def sizes(source, builds=ROOT):
    """Of the release image, and only if it was built from the source that was checked."""
    import size_gate
    build = builds / "build-release"
    try:
        if json.loads((build / "kit.json").read_text())["source"] != source:
            return {}
        s = size_gate.sections((build / "recorder.elf").read_bytes())
        return {"image": (build / "recorder.bin").stat().st_size, "memory_fixed": s[".dram0.data"] + s[".dram0.bss"]}
    except (OSError, KeyError, ValueError):
        return {}


def entry(folder, source, builds=ROOT):
    """One line of the history, from the folder of one report. None if nothing was measured."""
    report = json.loads((folder / "report.json").read_text())
    values, recorded = {}, dict(map(tuple, report["values"]))
    if (folder / "bench.json").exists():
        values.update(presses(json.loads((folder / "bench.json").read_text())))
    if "heap" in recorded:
        values.update(memory_free=int(recorded["heap"]["internal_free"]), memory_lowest=int(recorded["heap"]["internal_min"]))
    if "transfer" in recorded:
        values["wav_rate"] = recorded["transfer"]["wav_rate"]
    if not values:
        return None
    values.update(sizes(source, builds))
    t = folder.name
    commit = subprocess.run(["git", "rev-parse", "--short=7", "HEAD"], cwd=ROOT, capture_output=True, text=True).stdout.strip()
    return {"date": f"{t[:4]}-{t[4:6]}-{t[6:8]} {t[9:11]}:{t[11:13]}", "version": (ROOT / "version.txt").read_text().split()[0], "commit": commit,
            "source": (source or "unknown")[:10], "good": all(c["result"] != "FAIL" for c in report["checks"]), "simulated": report["simulated"],
            **({"short": True} if report.get("short") else {}), "values": values}


def slower(rows, new):
    """What got noticeably worse in `new`, compared with the best of the last good checks in `rows`."""
    good, out = [r for r in rows if r.get("good") and not r.get("old")][-RECENT:], []
    for key, (name, unit, more, fixed, share) in VALUES.items():
        past = [r["values"][key] for r in good if key in r["values"]]
        if key not in new["values"] or not past:
            continue
        best, now = (max if more else min)(past), new["values"][key]
        if (best - now if more else now - best) > max(fixed, share * best):
            out.append((key, f"{name}: {now:,} {unit} instead of {best:,}"))
    return out


def add(folder, source, history=HISTORY, page=PAGE, builds=ROOT):
    """Adds one full check and writes the page. Returns the sentences to show."""
    new, rows = entry(folder, source, builds), load(history)
    if not new:
        return ["Nothing was measured, so the performance history stays as it is."]
    if any(r.get("date") == new["date"] and not r.get("old") for r in rows):
        return [f"The check of {new['date']} is already in the performance history."]
    worse, first = slower(rows, new), not any(r.get("good") and not r.get("old") for r in rows)
    history.parent.mkdir(parents=True, exist_ok=True)
    with open(history, "a") as f:
        f.write(json.dumps(new) + "\n")
    write_page(rows + [new], page)
    said = [f"SLOWER OR LARGER than before: {x}" for _, x in worse]
    if not worse:
        said.append("Performance: there is no earlier good check to compare with." if first else "Performance: nothing is noticeably slower or larger than in the last good checks.")
    return said + [f"Performance over time: {page}"]


# ---- The page: one row per value with a small line, so a slowdown shows as a step upwards ----------------------------------

def number(v, unit):
    if v is None:
        return "–"
    return f"{v / 1024:,.0f} KB" if unit == "bytes" else f"{v:,} {unit}"


W, H = 340, 64


def chart(key, rows, old):
    name, unit, *_ = VALUES[key]
    points = [(i, r["values"][key]) for i, r in enumerate(rows) if key in r["values"]]
    if not points:
        return '<span class="quiet">not measured yet</span>'
    top, bottom = max(v for _, v in points), min(v for _, v in points)
    # The old value belongs in the picture, unless it is so far away that it would flatten every change of today.
    near = old is not None and bottom / 1.2 <= old <= top * 1.2
    if near:
        top, bottom = max(top, old), min(bottom, old)
    pad = max((top - bottom) * 0.12, top * 0.04)
    top, bottom = top + pad, bottom - pad
    x = lambda i: 10 + (W - 20) * (i / (len(rows) - 1) if len(rows) > 1 else 0.5)
    y = lambda v: 6 + (H - 12) * (top - v) / (top - bottom)
    out = [f'<svg viewBox="0 0 {W} {H}" role="img" aria-label="{html.escape(name)} over time, latest {html.escape(number(points[-1][1], unit))}">',
           f'<line class="axis" x1="0" x2="{W}" y1="{H - 1}" y2="{H - 1}"/>']
    if near:
        out.append(f'<line class="old" x1="0" x2="{W}" y1="{y(old):.1f}" y2="{y(old):.1f}"/>')
    for (i, a), (j, b) in zip(points, points[1:]):
        out.append(f'<line class="line{" gap" if j > i + 1 else ""}" x1="{x(i):.1f}" y1="{y(a):.1f}" x2="{x(j):.1f}" y2="{y(b):.1f}"/>')
    # One round mark per check while they fit; the last one always. The invisible area around each one takes the pointer.
    step = (W - 20) / max(1, len(rows) - 1)
    for i, v in points:
        r = rows[i]
        tip = f'{r["date"]} · {r["version"]} · {r["commit"]}{"" if r["good"] else " · check failed"}|{number(v, unit)}'
        shown = step >= 12 or i == points[-1][0] or not r["good"]
        out.append(f'<g class="p{"" if shown else " small"}{"" if r["good"] else " bad"}" data-tip="{html.escape(tip)}"><rect x="{x(i) - max(12, step / 2):.1f}" y="0" width="{max(24, step):.1f}" height="{H}"/>'
                   f'<circle cx="{x(i):.1f}" cy="{y(v):.1f}" r="4"/></g>')
    return "".join(out) + "</svg>" + ("" if near or old is None else f'<span class="quiet">old firmware far {"above" if old > top else "below"}</span>')


STYLE = """
:root{color-scheme:light dark;--bg:#fff;--ink:#191919;--soft:#666;--grid:#e7e7e7;--axis:#c2c2c2;--blue:#257de0;--good:#006c10}
@media(prefers-color-scheme:dark){:root{--bg:#191919;--ink:#efefef;--soft:#9c9c9c;--grid:#303030;--axis:#474747;--blue:#338ced;--good:#53c556}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--ink);font:15px/1.45 system-ui,sans-serif}
main{max-width:960px;margin:0 auto;padding:40px 24px 80px}h1{font-size:26px;margin:0 0 4px}h2{font-size:17px;margin:40px 0 4px}
p{margin:6px 0;max-width:70ch}.quiet{color:var(--soft);font-size:13px}.scroll{overflow-x:auto}
table{border-collapse:collapse;width:100%;font-variant-numeric:tabular-nums}th{font-weight:500;color:var(--soft);font-size:13px;text-align:right;padding:8px 12px 8px 0;white-space:nowrap}
td{border-top:1px solid var(--grid);padding:8px 12px 8px 0;text-align:right;white-space:nowrap}th:first-child,td:first-child{text-align:left;white-space:normal;min-width:150px}
td.c{width:340px;min-width:240px;text-align:left;padding-right:0}td.c .quiet{display:block}svg{display:block;width:100%;height:auto;overflow:visible}
.axis{stroke:var(--grid)}.old{stroke:var(--soft);stroke-dasharray:4 4}.line{stroke:var(--blue);stroke-width:2;stroke-linecap:round}.gap{stroke-dasharray:1 6}
.p rect{fill:transparent}.p circle{fill:var(--blue);stroke:var(--bg);stroke-width:2}.p.bad circle{fill:var(--bg);stroke:var(--blue)}.p.small circle{opacity:0}.p:hover circle{opacity:1;r:6px}
.key{display:flex;gap:20px;flex-wrap:wrap;margin:14px 0;color:var(--soft);font-size:13px}.key svg{display:inline-block;width:28px;height:10px;vertical-align:middle;margin-right:6px}
.box{border:1px solid var(--axis);border-radius:8px;padding:12px 16px;margin:20px 0}.box b{display:block}.box ul{margin:6px 0 0;padding-left:20px}
#tip{position:fixed;display:none;pointer-events:none;background:var(--ink);color:var(--bg);border-radius:6px;padding:6px 10px;font-size:13px}#tip b{display:block}
summary{cursor:pointer;margin-top:40px}
"""
SCRIPT = """
const t=document.getElementById('tip');
document.querySelectorAll('.p').forEach(p=>{p.onmousemove=e=>{const [a,b]=p.dataset.tip.split('|');t.replaceChildren(Object.assign(document.createElement('b'),{textContent:b}),a);
t.style.display='block';t.style.left=Math.min(e.clientX+14,innerWidth-t.offsetWidth-8)+'px';t.style.top=(e.clientY-t.offsetHeight-10)+'px'};p.onmouseleave=()=>t.style.display='none'});
"""


def write_page(history, page=PAGE):
    old = next((r for r in history if r.get("old")), {"values": {}})
    rows = [r for r in history if not r.get("old")]
    e = html.escape
    body = []
    if rows:
        last = rows[-1]
        body.append(f'<p>{len(rows)} full check{"s" if len(rows) != 1 else ""} so far. Latest: {e(last["date"])}, version {e(last["version"])}, commit {e(last["commit"])}, {"no check failed" if last["good"] else "<b>a check failed</b>"}.</p>')
        if last.get("simulated"):
            body.append("<p><b>Simulated: these are not times of a real Recorder.</b></p>")
        worse = slower(rows[:-1], last)
        if len(rows) == 1:
            body.append('<div class="box"><b>Only one check so far</b>There is no trend to see yet. The next full check adds the second point.</div>')
        elif worse:
            body.append('<div class="box"><b>⚠ Slower or larger than in the last good checks</b><ul>' + "".join(f"<li>{e(x)}</li>" for _, x in worse) + "</ul></div>")
        else:
            body.append('<div class="box"><b>✓ Nothing is noticeably slower or larger</b>Compared with the best of the last good checks.</div>')
    else:
        worse = []
        body.append("<p>No full check yet.</p>")
    body.append('<div class="key"><span><svg viewBox="0 0 28 10"><line class="line" x1="0" x2="28" y1="5" y2="5"/></svg>new firmware</span><span><svg viewBox="0 0 28 10"><line class="old" x1="0" x2="28" y1="5" y2="5"/></svg>old firmware</span>'
                '<span><svg viewBox="0 0 28 10"><g class="p bad"><circle cx="14" cy="5" r="4"/></g></svg>a check failed in that run</span><span>Point at a mark for its date and value.</span></div>')
    bad = {k for k, _ in worse}
    for title, note, keys in (
            ("Button presses", "From the button to the finished screen, measured by the Recorder. Median of 10 presses. Lower is better.", [k for k in VALUES if k.startswith("press.")]),
            ("Memory, size and transfer", "More free memory and a faster transfer are better; a smaller image and less fixed memory are better.", list(OTHER))):
        body.append(f'<h2>{title}</h2><p class="quiet">{note}</p><div class="scroll"><table><tr><th></th><th>Latest</th><th>Check before</th><th>Old firmware</th><th style="text-align:left">Over time</th></tr>')
        for k in keys:
            name, unit = VALUES[k][:2]
            values = [r["values"].get(k) for r in rows] or [None]
            before = values[-2] if len(values) > 1 else None
            body.append(f'<tr><td>{"⚠ " if k in bad else ""}{e(name)}</td><td><b>{number(values[-1], unit)}</b></td><td>{number(before, unit)}</td>'
                        f'<td>{number(old["values"].get(k), unit)}</td><td class="c">{chart(k, rows, old["values"].get(k))}</td></tr>')
        body.append("</table></div>")
    body.append(f'<p class="quiet">Old firmware: {e(old.get("note", "not in the history"))}</p>')
    body.append('<details><summary>All numbers</summary><div class="scroll"><table><tr><th></th>' + "".join(f'<th>{e(r["date"])}<br>{e(r["commit"])}{"" if r["good"] else "<br>failed"}</th>' for r in rows) + "</tr>")
    for k, (name, unit, *_) in VALUES.items():
        body.append(f"<tr><td>{e(name)}, {unit}</td>" + "".join(f'<td>{r["values"][k]:,}</td>' if k in r["values"] else "<td>–</td>" for r in rows) + "</tr>")
    body.append("</table></div></details>")
    page.parent.mkdir(parents=True, exist_ok=True)
    page.write_text(f'<!DOCTYPE html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width"><title>Recorder performance</title><style>{STYLE}</style>'
                    f'<main><h1>Recorder performance</h1>{"".join(body)}</main><div id="tip"></div><script>{SCRIPT}</script></html>\n')


def main():
    a = sys.argv[1:]
    if a[:1] == ["add"] and len(a) == 2:
        folder = pathlib.Path(a[1]).resolve()
        report = json.loads((folder / "report.json").read_text())
        ran = {c["name"] for c in report["checks"]}
        if report["simulated"] or not {"restarts", "presses", "sleep"} <= ran:
            sys.exit("Only a full check of a real Recorder belongs in the history.")
        import size_gate
        print("Commit and source are taken from this folder as it is now. Correct them in docs/performance.jsonl if the check ran on others.")
        return print("\n".join(add(folder, size_gate.source_digest())))
    if a:
        sys.exit(__doc__)
    write_page(load(HISTORY))
    print(PAGE)


if __name__ == "__main__":
    main()
