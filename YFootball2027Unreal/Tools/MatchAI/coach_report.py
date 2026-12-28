"""Reconcile real full matches, tactical decisions and short withdrawal comparisons."""
from collections import Counter
from pathlib import Path
import csv
import json
import random
import sys

root = Path(sys.argv[1])
archive = Path("model/studio/reports/ai_coach52")
base = archive / "base"


def read(path):
    with path.open() as stream:
        return [{k: float(v) if "." in v else int(v) for k, v in r.items()} for r in csv.DictReader(stream)]


def total(rows, keys):
    return {k: round(sum(r[k] for r in rows), 3) for k in keys.split()}


def summary(rows):
    result = total(rows, "goals shots attacks box blank dryRuns wideL wideR pressed highLoss below45 subs")
    result.update(teamGames=len(rows), repeatLoss=sum(max(r['trappedL'], r['trappedR']) >= 2 for r in rows),
                  repeatWing=sum(max(r['wideL'], r['wideR']) >= 3 for r in rows),
                  avgStamina=round(sum(r['avgStamina'] for r in rows) / len(rows), 2))
    return result


def paired_intervals(previous, bench, group):
    """Keep both teams and exchanged home/away fixtures together in each draw."""
    width = 4 if group == "hold" else 2
    def counts(rows):
        for i in range(0, len(rows), width):
            games = rows[i:i + width]
            if width == 4:
                assert games[0]['key'] + 1 == games[2]['key']
            s = summary(games)
            yield (s['highLoss'], s['pressed'], s['box'], s['attacks'], s['repeatLoss'], width)

    blocks = [a + b for a, b in zip(counts(previous), counts(bench))]
    changes = {'lossPP': [], 'boxPP': [], 'repeatLossPP': []}
    rng = random.Random(52)
    for _ in range(2000):
        sample = rng.choices(blocks, k=len(blocks))
        sums = list(map(sum, zip(*sample)))
        for i, values in zip((0, 2, 4), changes.values()):
            if sums[i + 7] and sums[i + 1]:
                values.append(100 * (sums[i + 6] / sums[i + 7] - sums[i] / sums[i + 1]))
    result = {}
    for name, values in changes.items():
        values.sort()
        result[name] = [round(values[int(p * len(values))], 2) for p in (.025, .975)]
    return result


def build(group, count):
    previous = read(base / (group + ".csv"))
    current = read(root / (group + ".csv"))
    bench = read(root / ("bench_" + group + ".csv"))
    last = read(archive / "verified" / (group + ".csv"))
    last_bench = read(archive / "verified" / ("bench_" + group + ".csv"))
    fixtures = [(r['key'], r['team'], r['style']) for r in previous]
    assert len(set(fixtures)) == len(fixtures) == count * 2
    for rows in (current, bench, last, last_bench):
        assert [(r['key'], r['team'], r['style']) for r in rows] == fixtures
        assert all(r['box']+r['blank'] == r['attacks'] and r['highLoss'] <= r['pressed'] for r in rows)
    events = read(root / ("events_" + group + ".csv"))
    changes = [r for r in read(root / ("staff_" + group + ".csv")) if r["move"] == 4]
    for team in bench:
        subs = [e for e in changes if (e['key'], e['team']) == (team['key'], team['team'])]
        assert team["subs"] == len(subs) <= 5
        assert len({e['samplesOrIn'] for e in subs}) == len(subs)
        assert all(e['minute'] >= 45 and 1 <= e['sideOrSlot'] <= 10 for e in subs)
    arms = read(root / ("arms_" + group + ".csv"))
    assert len(arms) == 2 * sum(e['result'] == 0 for e in events)
    decisions = {}
    local = []
    for row in events:
        idx = row["key"], row["team"]
        if row["result"] == 0:
            assert idx not in decisions
            decisions[idx] = [row]
            local.append(decisions[idx])
        else:
            assert decisions[idx][0]["move"] == row["move"]
            assert row['result'] in (1, 2, 3, 4, 6)
            if row['result'] == 1:
                assert row['trials'] >= (4 if row['move'] == 2 else 2)
            assert 0 <= row['failures'] <= row['trials']
            if row['result'] in (1, 2, 3):
                better = row["failures"]*row["samplesOrIn"] < row["beforeOrOut"]*row["trials"]
                assert better == (row['result'] == 1)
            decisions[idx].append(row)
            if row["result"] != 2:
                del decisions[idx]
    for ev, off, on in zip(local, arms[::2], arms[1::2]):
        assert off['active'] == 0 and on['active'] == 1
        assert all(off[k] == on[k] for k in ('key', 'team', 'tick', 'move', 'side', 'style', 'formation', 'start'))
        assert all(ev[0][k] == off[k] for k in ('key', 'team', 'move'))
        assert ev[0]['minute'] == off['start'] and ev[0]['sideOrSlot'] == off['side']
        for arm in (off, on):
            assert 0 <= arm['start'] <= arm['end'] <= arm['start'] + 19.02
            assert min(arm['xg'], arm['xga']) >= 0
        cases.append([group, ev, off, on])
    result = {label: summary(rows) for label, rows in zip(('before','current','bench'),(previous,current,bench))}
    result['benchMinusBefore95'] = paired_intervals(previous, bench, group)
    result['chapter52'] = {'current': summary(last), 'bench': summary(last_bench)}
    result['vs52Intervals'] = {'current': paired_intervals(last, current, group),
                               'bench': paired_intervals(last_bench, bench, group)}
    result['byStyle'] = {str(i): [summary([r for r in arm if r['style'] == i])
                                  for arm in (previous,current,bench)] for i in range(4)}
    result['arms'] = {}
    for m, label in enumerate(('escape','shield','create'), 1):
        part = [r for r in arms if r["move"] == m]
        def split(field):
            return {value: [total([r for r in part[j::2] if r[field] == value],
                                  'box shots against xg xga attacks') for j in (0, 1)]
                    for value in sorted({r[field] for r in part})}

        result['arms'][label] = {
            'byFormation': split('formation'),
            'byStyle': split('style'),
            'events': dict(Counter(r["result"] for r in events if r["move"] == m)),
            'withdrawThenContinue': [total(part[j::2], 'pressed loss sameLoss wing attacks box shots against xg xga')
                                     for j in (0,1)]}
    return result


cases = []
report = {"main": build("main", 108), "hold": build("hold", 24)}
assert read(root/"sample.csv") == read(root/"main.csv")[:2]
(root/"summary.json").write_text(json.dumps(report,indent=2)+"\n")
template = Path(__file__).with_name("coach52.html").read_text()
(root/"index.html").write_text(template.replace("/*DATA*/",json.dumps(cases,separators=(',',':'))))
print("Verified", len(cases), "decisions in 132 matches and 132 additional matches with reserves")
