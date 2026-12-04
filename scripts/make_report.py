"""Builds output/a2-comparison/results/index.html from comparison.json and chain.json."""
import html, json, statistics
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
R = ROOT / "output/a2-comparison/results"
cmp = json.loads((R / "comparison.json").read_text())
chain = json.loads((R / "chain.json").read_text())
NAMES = {"ch1": "CH1 Clean", "ch15": "CH1.5 Breakup", "ch3": "CH3 Metal", "ch2": "CH2 Heavy (modelled, control)"}
MODELS = ["3.0", "A2 lite", "A2 full"]
f = lambda name: name.replace(" ", "_")


def cell(v, best=False):
    return f"<td class='num{' best' if best else ''}'>{v}</td>"


rows_acc, rows_cpu, rows_bal, listen = [], [], [], []
for tag in ("ch1", "ch15", "ch3"):
    m = cmp[tag]["models"]
    esr = {k: m[k]["esr_db"] for k in MODELS if k in m}
    best = min(esr, key=esr.get)
    rows_acc.append(f"<tr><th>{NAMES[tag]}</th>" + "".join(cell(f"{esr[k]:.1f} dB <small>({100 * m[k]['esr']:.2f}%)</small>", k == best) for k in MODELS) + "</tr>")
    cpu = {k: m[k]["cpu"]["core_percent"] for k in m}
    rows_cpu.append(f"<tr><th>{NAMES[tag]}</th>" + cell(f"{cpu['3.0']:.2f}%") +
                    cell(f"{cpu['A2 lite (fast path)']:.2f}%") + cell(f"{cpu['A2 full (fast path)']:.2f}%") +
                    "".join(cell(f"{chain[tag]['builds'][k]['core_percent']:.2f}%") for k in MODELS) + "</tr>")
    for k in MODELS:
        bands = m[k]["octave_bands"]
        rows_bal.append(f"<tr><th>{NAMES[tag]} · {k}</th>" + "".join(
            f"<td class='num' style='color:{'var(--bad)' if abs(v['balance_db']) > 3 else 'inherit'}'>{v['balance_db']:+.1f}</td>" for v in bands.values()) + "</tr>")
    clips = [("Real amp (recording)", f"{tag}-amp-precab.wav")] + [(f"{k} capture", f"{tag}-{f(k)}-precab.wav") for k in MODELS]
    full = [(f"{k} through Monolith", f"{tag}-{f(k)}-monolith.wav") for k in MODELS]
    def players(items):
        return "".join(f"<div class='clip'><span>{html.escape(t)}</span><audio controls preload='none' src='{s}'></audio></div>" for t, s in items)
    listen.append(f"<section><h3>{NAMES[tag]}</h3><p class='note'>Raw captures before the cabinet, beside the real amp (the accuracy test; harsh by nature):</p>{players(clips)}"
                  f"<p class='note'>The same passage through the whole Monolith amp, cab and tone stack (what a player hears):</p>{players(full)}</section>")
gain = {k: {t: cmp[t]["models"]["3.0"]["esr_db"] - cmp[t]["models"][k]["esr_db"] for t in ("ch1", "ch15", "ch3")} for k in MODELS[1:]}
amp = {k: statistics.mean(chain[t]["builds"][k]["core_percent"] for t in ("ch1", "ch15", "ch3")) for k in MODELS}
diff = {k: [chain[t]["builds"][k]["difference_from_3_0_db"] for t in ("ch1", "ch15", "ch3")] for k in MODELS[1:]}
closer = lambda k: ", ".join(f"{NAMES[t].split(' ')[0]} {v:+.1f} dB" for t, v in gain[k].items())
verdict = f"""<h2>Verdict</h2><ul>
<li><b>A2 full</b> is closer to the real amp than 3.0 on every channel ({closer('A2 full')}; positive is closer). The whole amp costs {amp['A2 full']:.1f}% of a core against {amp['3.0']:.1f}% for 3.0.</li>
<li><b>A2 lite</b> runs the whole amp at {amp['A2 lite']:.1f}% of a core, {100 * (1 - amp['A2 lite'] / amp['3.0']):.0f}% less than 3.0. It is closer than 3.0 on CH1.5 and CH3 but further on CH1 ({closer('A2 lite')}), where its top two octaves are wrong.</li>
<li>Through the cab and tone stack, what changes between 3.0 and A2 sits {-max(max(v) for v in diff.values()):.0f} to {-min(min(v) for v in diff.values()):.0f} dB below the signal: a refinement, not a different amp. The largest change is CH3, then CH1's top end.</li>
<li>The deciding test is by ear: the "through Monolith" clips below, or the two test plugins in a DAW beside Monolith 3.0.</li></ul>"""
c2 = chain["ch2"]["builds"]
control = " · ".join(f"{k} {c2[k]['core_percent']:.2f}%" for k in MODELS)
bands_head = "".join(f"<th class='num'>{b if int(b) < 1000 else str(int(b) // 1000) + 'k'}</th>" for b in cmp["ch1"]["models"]["3.0"]["octave_bands"])

page = f"""<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Monolith 3.0 vs 3.1 A2</title>
<style>
:root{{--bg:#0f1213;--fg:#e9ecec;--dim:#9aa3a5;--line:#2a3133;--card:#161b1c;--good:#7fe3a0;--bad:#ff9a7a}}
@media (prefers-color-scheme: light){{:root{{--bg:#f6f7f7;--fg:#141819;--dim:#5c6567;--line:#d7dcdd;--card:#fff;--good:#11813c;--bad:#c4421c}}}}
body{{margin:0;background:var(--bg);color:var(--fg);font:15px/1.5 -apple-system,system-ui,sans-serif}}
main{{max-width:1040px;margin:0 auto;padding:28px 16px 64px}}
h1{{font-size:26px;margin:0 0 4px}} h2{{font-size:18px;margin:36px 0 8px}} h3{{margin:18px 0 6px;font-size:15px}}
p.lede,.note{{color:var(--dim)}} table{{border-collapse:collapse;width:100%;background:var(--card);border:1px solid var(--line);border-radius:8px;overflow:hidden}}
th,td{{padding:7px 10px;border-bottom:1px solid var(--line);text-align:left;font-weight:500}} thead th{{color:var(--dim);font-size:12px;text-transform:uppercase;letter-spacing:.04em}}
td.num,th.num{{text-align:right;font-variant-numeric:tabular-nums}} td.best{{color:var(--good);font-weight:650}} small{{color:var(--dim)}}
.wrap{{overflow-x:auto}} section{{background:var(--card);border:1px solid var(--line);border-radius:8px;padding:6px 16px 14px;margin:12px 0}}
.clip{{display:flex;align-items:center;gap:12px;margin:6px 0;flex-wrap:wrap}} .clip span{{min-width:210px}} audio{{height:34px;max-width:100%}}
</style></head><body><main>
<h1>Monolith 3.0 vs 3.1 A2</h1>
<p class="lede">The three captured channels retrained with NAM's A2 recipe on the same recordings, compared with the shipped 3.0 captures on audio neither model trained on. Test build only, never distributed.</p>
{verdict}
<h2>How close to the real amp</h2>
<p class="note">Error-to-signal ratio on each channel's held-out 27 s, raw capture against the amp recording. Lower is closer; green is best.</p>
<div class="wrap"><table><thead><tr><th></th><th class="num">3.0</th><th class="num">A2 lite (3 ch)</th><th class="num">A2 full (8 ch)</th></tr></thead><tbody>{''.join(rows_acc)}</tbody></table></div>
<h2>CPU, one core at 48 kHz / 128 samples</h2>
<p class="note">Capture alone (plugin's NAM code, A2 on its fast path), then the whole Monolith engine. Control, CH2 (no capture, same in every build): {control}.</p>
<div class="wrap"><table><thead><tr><th></th><th class="num">3.0 capture</th><th class="num">A2 lite capture</th><th class="num">A2 full capture</th><th class="num">Monolith 3.0</th><th class="num">Monolith A2 lite</th><th class="num">Monolith A2 full</th></tr></thead><tbody>{''.join(rows_cpu)}</tbody></table></div>
<h2>Tonal balance against the amp, per octave (dB)</h2>
<p class="note">Model level minus amp level in each octave of the held-out passage. Beyond ±3 dB is marked.</p>
<div class="wrap"><table><thead><tr><th></th>{bands_head}</tr></thead><tbody>{''.join(rows_bal)}</tbody></table></div>
<h2>Listen</h2>{''.join(listen)}
</main></body></html>"""
(R / "index.html").write_text(page)
print(R / "index.html")
