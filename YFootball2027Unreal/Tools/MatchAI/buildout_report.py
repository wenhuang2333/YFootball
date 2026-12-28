"""Compare natural releases and fixed pressure windows without mixing denominators."""
from pathlib import Path
import csv
import json
import sys
import random

root = Path(sys.argv[1])


def read(name, folder=root):
    with (folder / (name + ".csv")).open() as stream:
        return [{k: float(v) if "." in v else int(v) for k, v in r.items()} for r in csv.DictReader(stream)]


def flags(r):
    kick = r["release"] >= 0
    own = r["stable"] // 11 == r["team"]
    back = kick and r["gain"] < -1.5
    danger = not own and 0 <= r["net"] < 23
    return dict(release=kick, noOutlet=kick and not r["offers"], back=back,
                centralBack=back and abs(r["targetY"]) < 15, backKept=back and own,
                backDanger=back and danger, ground=kick and r["type"] == 0, loft=kick and r["type"] == 1,
                clear=kick and r["type"] == 2, own=own, gain=own and r["progress"] >= 8,
                danger=danger, earlyDanger=danger and r["when"] < 30,
                third=r["third"] >= 0, loss=r["loss"] >= 0, observed=r["exposed"] >= 0,
                exposed=r["exposed"] == 1, shot=r["shot"] >= 0, dead=r["dead"] >= 0)


def stats(group):
    total = {"n": len(group)}
    for r in group:
        for k, v in flags(r).items():
            total[k] = total.get(k, 0) + int(v)
    return total


def intervals(groups, suffix):
    # Resample whole games, or the two fixtures sharing one holdout seed.
    # The two arms always draw the same game keys.
    keys = sorted({r["key"] for g in groups for r in g})
    block = 2 if suffix else 1
    pairs = [[stats([r for r in g if r["key"] in keys[i:i+block]]) for g in groups]
             for i in range(0, len(keys), block)]
    names = ("danger", "shot", "third", "own", "clear", "gain", "exposed", "loss")
    draws = {k: [] for k in names}
    rng = random.Random(5003)
    for _ in range(2000):
        sample = rng.choices(pairs, k=len(pairs))
        for k in names:
            hits = [sum(g.get(k, 0) for g in arm) / max(1, sum(g["n"] for g in arm))
                    for arm in zip(*sample)]
            draws[k].append(100 * (hits[1] - hits[0]))
    return {k: [round(sorted(v)[j], 2) for j in (49, 1949)] for k, v in draws.items()}


if "styles" in sys.argv:
    report = []
    for name in ("paired", "current"):
        data = read(name)
        assert {r["key"] for r in data} == set(range(80))
        assert all(r["team"] == r["key"] % 2 and r["style"] == r["key"] // 4 % 5 and
                   r["mode"] == -1 for r in data)
        pressure = [r for r in data if r["pressure"] < 3]
        for i, style in enumerate(("possession", "long", "counter", "wing", "balanced")):
            for boost in (0, 1):
                rows = [r for r in pressure if r["style"] == i and r["key"] // 2 % 2 == boost]
                report.append(dict(version=name, style=style, boost=15 * boost, **stats(rows)))
    with (root / "styles.csv").open("w") as stream:
        writer = csv.DictWriter(stream, fieldnames=report[0], lineterminator="\n")
        writer.writeheader()
        writer.writerows(report)
    sys.exit(0)


reference = Path("model/studio/reports/ai_buildup50/verified")


def historical(suffix):
    entries = read("paired" + suffix, reference)
    previous = {(r["key"], r["tick"]): r for r in entries if r["mode"] == 0}
    return [r for r in entries if r["mode"] == 2 and flags(r)["clear"]
            and not flags(previous[r["key"], r["tick"]])["clear"]]


if "--select" in sys.argv:
    with (root / "added.txt").open("w") as out:
        for suffix in ("", "_hold"):
            for row in historical(suffix):
                print(row["key"], row["tick"], file=out)
    sys.exit(0)


def register(group, before, after):
    assert len(before) == len(after) > 0
    for a, b in zip(before, after):
        assert all(a[k] == b[k] for k in ("key", "tick", "team", "style", "skill"))
        cases.append([group, a["key"], a["tick"], a["team"], *[
            [r[k] for k in ("release", "actor", "type", "receiver", "stable", "third", "loss",
                            "exposed", "shot", "offers", "gain", "targetY", "net", "progress")] for r in (a, b)],
                      a["style"], a["skill"]])


def cohort(suffix, count):
    old, new = (read(n + suffix) for n in ("paired", "current"))
    expected = ({5013377 + i*13649 + flip for i in range(12) for flip in (0, 1)}
                if suffix else {821917 + i*13649 for i in range(count)})
    assert {r["mode"] for r in old} == {-1, 0, 1, 2, 3, 4}
    assert {r["mode"] for r in new} == {-1, 0}
    for data in old, new:
        assert {r["key"] for r in data} == expected
        assert len({(r["key"], r["tick"], r["mode"]) for r in data}) == len(data)
        assert len({r["key"] for r in data}) == count
        for r in data:
            assert -1 <= r["release"] <= 90 and -1 <= r["shot"] <= 240
            assert (r["when"] >= 0) == (r["stable"] >= 0)
            assert r["actor"] // 11 == r["team"] and r["actor"] % 11 != 0
            if r["mode"] == -1:
                assert r["release"] == 0 and r["x"] <= -30
            if r["third"] >= 0:
                assert len({r["actor"], r["second"], r["third"]}) == 3
                assert r["stable"] == r["second"] and r["third"] // 11 == r["team"]
            assert r["exposed"] < 0 or r["loss"] >= 0
    stages = [[r for r in old if r["mode"] == m] for m in (0, 1, 2)]
    for stage in stages:
        assert [(r["key"], r["tick"], r["team"]) for r in stage] == [
            (r["key"], r["tick"], r["team"]) for r in stages[0]]
    natural = [[r for r in data if r["mode"] == -1 and r["pressure"] < 3] for data in (old, new)]
    result = {"paired": [stats(g) for g in stages], "natural": [stats(g) for g in natural]}
    for i, label in enumerate(("ground", "loft", "clear")):
        result[label] = [stats([r for r in g if r["type"] == i]) for g in natural]
    result["allReleases"] = [stats([r for r in data if r["mode"] == -1]) for data in (old, new)]
    result["perGame"] = {key: [stats([r for r in g if r["key"] == key]) for g in natural]
                         for key in sorted({r["key"] for r in old})}
    result["naturalDeltaCI95pp"] = intervals(natural, suffix)
    result["pairedDeltaCI95pp"] = intervals((stages[0], stages[2]), suffix)
    result["changes"] = {}
    for k in ("clear", "danger", "exposed", "third", "shot", "loss", "gain", "centralBack"):
        delta = [int(flags(b)[k]) - int(flags(a)[k]) for a, b in zip(stages[0], stages[2])]
        result["changes"][k] = dict(removed=delta.count(-1), added=delta.count(1))
    # The original chapter-50 build is the authoritative reference.
    original = read("current" + suffix, reference)
    for m in (-1, 0):
        assert [r for r in original if r["mode"] == m] == [
            {k: r[k] for k in original[0]} for r in old if r["mode"] == m]
    clear = [[r for r in old if r["mode"] == m] for m in (3, 4)]
    assert [(r["key"], r["tick"] + r["release"], r["actor"]) for r in clear[0] if flags(r)["clear"]] == [
        (r["key"], r["tick"], r["actor"]) for r in original if r["mode"] == -1 and flags(r)["clear"]]
    historic = [[r for r in added if r["mode"] == m and r["key"] in expected] for m in (5, 6)]
    assert historical(suffix) == [{k: (2 if k == "mode" else r[k]) for k in original[0]} for r in historic[0]]
    index = int(bool(suffix))
    register(index, stages[0], stages[2])
    register(index + 2, *clear)
    register(index + 4, *historic)
    result["clearanceDecisions"] = [stats(g) for g in clear]
    result["historicalAdded"] = [stats(g) for g in historic]
    result["breakdown"] = {}
    for name, groups in (("natural", natural), ("paired", [stages[0], stages[2]])):
        for label, field, lo, hi in [("lower", "skill", 0, 62), ("middle", "skill", 62, 67),
                                     ("higher", "skill", 67, 200)] + [
                (style, "style", i, i + 1) for i, style in enumerate(("possession", "long", "counter", "wing"))]:
            result["breakdown"][name + "_" + label] = [
                stats([r for r in arm if lo <= r[field] < hi]) for arm in groups]
    return result


cases = []
with (root / "added.csv").open() as source:
    header = (root / "paired.csv").open().readline()
    raw = source.read()
if not raw.startswith(header):
    (root / "added.csv").write_text(header + raw)
added = read("added")
assert len(added) == 62
output = {"main": cohort("", 108), "holdout": cohort("_hold", 24)}
(root / "summary.json").write_text(json.dumps(output, indent=2) + "\n")
template = Path(__file__).with_name("buildout50.html")
(root / "index.html").write_text(template.read_text().replace("/*CASES*/", json.dumps(cases)))
for group in output.values():
    print("natural", group["natural"])
    print("matched", group["paired"])
