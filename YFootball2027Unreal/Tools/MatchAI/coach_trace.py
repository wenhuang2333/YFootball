"""Reconcile chapter 50 release windows with coach state, including overlapping shots."""
import csv
import json
from collections import defaultdict
from pathlib import Path
import sys
import random


def read(path):
    with path.open() as file:
        return list(csv.DictReader(file))


def summarize(folder, group):
    file = {'main':'current', 'hold':'current_hold'}.get(group, group)
    releases = read(folder / (file + '.csv'))
    if group in ('previous', 'current'):
        sample = read(folder / (file + '-sample.csv'))
        assert sample and releases[:len(sample)] == sample
        assert {int(r['key']) for r in releases} == {11013377 + j*13649 + k for j in range(24) for k in range(2)}
    paired = defaultdict(dict)
    for frame in read(folder / (group + '-trace.csv')):
        events = paired[frame['key'], frame['tick'], frame['team']]
        assert frame['event'] not in events
        events[frame['event']] = frame
    rows = []
    for r in releases:
        if r['mode'] != '-1' or float(r['pressure']) >= 3:
            continue
        events = paired.pop((r['key'], r['tick'], r['team']))
        kick = events['kick']
        loss, shot = int(r['loss']), int(r['shot'])
        cover = loss + 30 if int(r['exposed']) >= 0 else -1
        for event, step in [('kick', 0), ('loss', loss), ('shot', shot), ('cover', cover)]:
            assert (event in events) == (step >= 0)
            if step >= 0:
                assert int(events[event]['step']) == step
        if cover >= 0:
            assert (int(events['cover']['central']) == 0) == (r['exposed'] == '1')
        rows.append(dict(key=r['key'], tick=r['tick'], team=r['team'], style=r['style'], skill=r['skill'],
                         move=int(kick['move']), rival=int(kick['rival']), central=int(kick['central']),
                         behind=int(kick['behind']), type=r['type'], loss=loss, cover=cover,
                         third=int(r['third']) >= 0, forward=int(r['stable'])//11 == int(r['team']) and float(r['progress']) >= 8,
                         danger=int(r['stable'])//11 != int(r['team']) and 0 <= float(r['net']) < 23,
                         exposed=int(r['exposed']), shot=shot, shotTick=int(r['tick']) + shot if shot >= 0 else -1))
    assert not paired and rows
    with (folder / (group + '-windows.csv')).open('w', newline='') as file:
        writer = csv.DictWriter(file, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)

    def count(part):
        shots = [r for r in part if r['shot'] >= 0]
        gaps = [r for r in part if r['exposed'] == 1]
        return dict(n=len(part), third=sum(r['third'] for r in part), forward=sum(r['forward'] for r in part),
                    clear=sum(r['type']=='2' for r in part), danger=sum(r['danger'] for r in part),
                    observed=sum(r['cover'] >= 0 for r in part), gaps=len(gaps),
                    unprotectedAtKick=sum(r['central'] == 0 for r in gaps), shotWindows=len(shots),
                    distinctFirstShots=len({(r['key'], r['team'], r['shotTick']) for r in shots}),
                    shotBeforeOrAtGap=sum(0 <= r['shot'] <= r['cover'] for r in gaps),
                    shotAfterGap=sum(r['shot'] > r['cover'] for r in gaps))

    return dict(all=count(rows), neither=count([r for r in rows if not r['move'] and not r['rival']]),
                byMove=[count([r for r in rows if r['move'] == m]) for m in range(4)])



def intervals(folder, previous, current, paired):
    """Bootstrap full fixtures. Repeated release windows share a single draw."""
    def blocks(tag):
        result = defaultdict(lambda: [0]*8)
        for row in read(folder / (tag + '-windows.csv')):
            key = int(row['key'])
            if paired:
                # Reverse fixture uses actual seed + 1 as its file key.
                key = (key - 11013377) // 13649
            row_counts = [1, int(row['shot']) >= 0, row['danger'] == 'True', row['type'] == '2',
                          row['third'] == 'True', row['forward'] == 'True',
                          int(row['exposed']) >= 0, int(row['exposed']) == 1]
            result[key] = [x+y for x, y in zip(result[key], row_counts)]
        return result

    old, new = blocks(previous), blocks(current)
    samples = [old[k]+new[k] for k in sorted(set(old) | set(new))]
    rng = random.Random(53)
    deltas = {name: [] for name in ['shotWindows', 'danger', 'clear', 'third', 'forward', 'gaps']}
    for _ in range(2000):
        totals = list(map(sum, zip(*rng.choices(samples, k=len(samples)))))
        for index, values in zip([1, 2, 3, 4, 5, 7], deltas.values()):
            denominator = 6 if index == 7 else 0
            if totals[8+denominator] and totals[denominator]:
                values.append(100*(totals[8+index]/totals[8+denominator] - totals[index]/totals[denominator]))
    result = {}
    for name, values in deltas.items():
        values.sort()
        result[name] = [round(values[int(len(values)*p)], 2) for p in (.025, .975)] if values else []
    return result


if __name__ == '__main__':
    root = Path(sys.argv[1])
    groups = ('previous', 'current') if sys.argv[2:] == ['fresh'] else ('main', 'hold')
    result = {g: summarize(root, g) for g in groups}
    if 'previous' in groups:
        result['current']['change95pp'] = intervals(root, 'previous', 'current', True)
    (root / 'trace.json').write_text(json.dumps(result, indent=2) + '\n')
    for group, summary in result.items():
        print(group, summary['all'])
