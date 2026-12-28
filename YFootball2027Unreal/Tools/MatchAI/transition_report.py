"""Verify event alignment, then render a portable per-player review."""
import csv
import json
import sys
from collections import defaultdict
from pathlib import Path

out = Path(sys.argv[1])
ref = Path("model/studio/reports/ai_transition48")
history = ref.parent / "ai_review47"


def rows(path):
    with path.open() as f:
        yield from csv.DictReader(f)


def forecasts(path, count):
    data = list(rows(path))
    assert len({x["seed"] for x in data}) == count
    groups = {}
    for kind, low, high in (("ground", 0, 15), ("ground", 15, 999999), ("free", 0, 999999),
                            ("level", 0, 999999), ("air", 0, 999999), ("rebound", 0, 999999),
                            ("challenger", 30, 999999)):
        sample = [r for r in data if r["kind"] == kind and "-1" not in (r["call"], r["winner"])
                  and low <= int(r["closed"]) - int(r["signal"]) < high]
        hits = sum(r["call"] == r["winner"] for r in sample)
        groups[f"{kind}_{low}"] = [hits, len(sample), round(100 * hits / len(sample), 2)]
    return groups


def stats(group):
    return dict(n=len(group), correct=sum(x["call"] == x["refWinner"] for x in group),
                unchanged=sum(x["winner"] == x["refWinner"] for x in group),
                multi=sum(x["back"] >= 3 for x in group),
                **{k: sum(x[k] > 0 for x in group) for k in
                   ("fixedFlip", "fixedSlow", "fixedTurn", "farTurn", "lost", "stop")},
                along_m=round(sum(x["carry"] for x in group), 3),
                forward=sum(x["firstPass"] == 1 for x in group),
                **{side + k: sum(x[("home" if (x["side"] == 0) == (side == "own") else "away") + k]
                                 for x in group) for k in ("Shots", "Goals") for side in ("own", "opp")})


def review(hold):
    path = out / ("paired_hold.csv" if hold else "paired.csv")
    pairs = defaultdict(list)
    for row in rows(path):
        key = int(row["key"]), int(row["signal"])
        pairs[key].append({k: float(v) if "." in v else int(v) for k, v in row.items()})
    before = forecasts(ref / ("base/hold.csv" if hold else "before/checks/forecast.csv"), 24 if hold else 108)
    after = forecasts(out / ("after/hold.csv" if hold else "after/checks/forecast.csv"), 24 if hold else 108)
    assert len(pairs) == before["ground_0"][1]
    assert all(key[1] > 0 for key in pairs)
    for versions in pairs.values():
        assert [v["mode"] for v in versions] == [0, 1, 2]
        assert len({v["mask"] for v in versions}) == 1
        assert len({v["winner"] for v in versions}) == 1, versions
    focus = {key: v for key, v in pairs.items() if v[0]["call"] != v[0]["winner"]
             and v[0]["back"] >= 3 and not v[0]["changed"]}
    if not hold:
        jobs = {(int(r["seed"]), int(r["signal"])): r for r in rows(history / "jobs.csv")}
        assert set(jobs) == set(pairs)
        assert all(v[0]["back"] == int(jobs[k]["jobsBackAtClose"]) for k, v in pairs.items())
        assert set(focus) == {k for k, j in jobs.items() if j["correct"] == "0"
                              and int(j["jobsBackAtClose"]) >= 3 and j["possessionChanges"] == "0"}
    long_rows = list(rows(out / ("long_hold.csv" if hold else "long.csv")))
    assert len(long_rows) == before["ground_15"][1]
    assert len({(r["key"], r["signal"]) for r in long_rows}) == len(long_rows)
    corrected = sum(r["adjusted"] == r["refWinner"] != r["original"] for r in long_rows)
    broken = sum(r["original"] == r["refWinner"] != r["adjusted"] for r in long_rows)
    result = {"before": before, "after": after,
              "long_same_state": {"n": len(long_rows), "corrected": corrected, "broken": broken}}
    for name, group in (("focus", focus.values()), ("all", pairs.values()),
                        ("regain", [v for v in pairs.values() if v[0]["side"] in (0, 1)
                                    and v[0]["side"] != v[0]["winner"]]),
                        ("correct", [v for v in pairs.values() if v[0]["call"] == v[0]["winner"]])):
        result[name] = [stats([v[i] for v in group]) for i in range(3)]
    assert result["correct"][2]["correct"] == result["correct"][0]["n"]
    assert result["regain"][2]["forward"] >= result["regain"][0]["forward"]
    assert result["focus"][2]["lost"] <= result["focus"][0]["lost"]
    result["by_match"] = []
    for key in sorted({k for k, _ in pairs}):
        sample = [v for (game, _), v in pairs.items() if game == key]
        result["by_match"].append({"key": key, "stages": [stats([v[i] for v in sample]) for i in (0, 1, 2)]})
    for k in ("multi", "fixedFlip", "fixedSlow"):
        assert result["focus"][2][k] < result["focus"][0][k], ("focus", k)
    return result, focus


main, events = review(False)
holdout, _ = review(True)
(out / "summary.json").write_text(json.dumps(dict(main=main, holdout=holdout), indent=2) + "\n")
tracks = defaultdict(lambda: defaultdict(lambda: [[], []]))
for r in rows(out / "tracks.csv"):
    key = int(r["key"]), int(r["signal"])
    if key in events:
        trace = tracks[key][int(r["slot"])][int(r["mode"]) // 2]
        assert len(trace) == int(r["offset"]) + 1
        trace.append(round(float(r["along"]), 2))
assert set(tracks) == set(events)
table = []
for key, (a, _, b) in events.items():
    assert sum(1 << i for i in tracks[key]) == a["mask"]
    assert all(baseline and new for baseline, new in tracks[key].values())
    table.append([*key, a["delay"], tracks[key], *[[x[k] for k in
                  ("back", "fixedFlip", "fixedSlow", "fixedTurn", "lost", "stop", "homeShots", "awayShots")]
                   for x in (a, b)]])
template = Path(__file__).with_name("transition_review.html").read_text()
(out / "index.html").write_text(template.replace("/*EVENTS*/", json.dumps(table, separators=(",", ":"))))
