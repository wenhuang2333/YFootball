"""Assemble the offline, read-only tactical board from recorded solver samples."""
from pathlib import Path
import csv
import hashlib
import json
import re
import sys

out = Path(sys.argv[1])
tools = Path(__file__).parent
summary = json.loads((out/'summary.json').read_text())
styles = ['控球游戏', '长传反击', '快速反击', '外侧传中', '均衡对照']
overlay = {}
marks = {}
squad = [line.split() for line in (out/'rosters.txt').read_text().splitlines()]
formations = {}
for board in sorted({p[0] for p in squad}):
    positions=tuple(p[4] for p in squad if p[:2]==[board,'100'])
    assert len(positions)==11 and positions not in formations
    formations[positions]='-'.join(board)


def read_attributes(entries):
    profiles=[json.loads(row) for row in entries]
    assert len(profiles)==22
    for row in profiles:
        assert len(row)==24 and all(type(x) is int and x>=0 for x in row)
        assert 0 < row[22] <= 100 and 0 <= row[23] <= 5
    return profiles


def read_frames(key, lines, expected):
    rows = [json.loads(line) for line in lines]
    assert len(rows) > 600 and rows[0][0] == 0 and rows[-1][:3] == [9000, 2, 5], (key, len(rows))
    if expected == 143 and len(rows[0]) == 144:
        expected=144
    for i,f in enumerate(rows):
        assert len(f) == expected and all(type(x) is int for x in f), (key,i,len(f))
        assert i == 0 or f[0] >= rows[i-1][0]
        assert -1 <= f[5] < 22 and -1 <= f[6] < 22
        if expected==144:
            assert f[143]>=0 and (f[143]==0 or f[0] in (4500,9000))
            assert not i or f[1]!=rows[i-1][1] or f[143]>=rows[i-1][143]
        if expected > 116:
            assert 0 <= f[116] <= 8 and -1 <= f[117] <= 1 and 0 <= f[118] <= 100
            assert all(-1 <= f[j] < 22 for j in (121,122,123,124,139,140,141,142))
            assert not (f[119] and f[120])
            assert all(f[j]<0 or f[j]//11==side for j,side in ((121,0),(122,1),(123,0),(124,1)))
            # Count overlaps explicitly in the archived first pass as well.
            if key != 'first':
                assert all(f[j]<0 or f[j]!=f[j+2] for j in (121,122)), (key,i)
            assert all(-1<=f[j]<=18 for j in range(30,116,4))
            assert i == 0 or f[129] >= rows[i-1][129]
            if f[120]:
                assert f[5] >= 0 and f[117] == f[5]//11
    marks[key] = dict(frames=len(rows), result=rows[-1][3:5],
                        added=[max(f[143] for f in rows if f[1]==half) for half in (1,2)] if expected==144 else [],
                        settledChanges=rows[-1][129] if expected>116 else None,
                        doubleDuty=sum(f[j]>=0 and f[j]==f[j+2] for f in rows if len(f)>116 for j in (121,122)),
                        air=sum(f[116]==6 for f in rows if len(f)>116),
                        duels=sum(f[116]==5 for f in rows if len(f)>116),
                        uncertain=sum(f[119] and f[117]<0 for f in rows if len(f)>116),
                        half=sum(f[119] and f[117]<0 and f[5]<0 and min(f[121:123])>=0 and
                                 not (f[135] or f[138]) for f in rows if len(f)>116),
                        rebound=sum(f[116]==8 for f in rows if len(f)>116))
    return rows


def screenshot_samples(log, frames, photos):
    # Pair by UE's render frame and log order. The match clock stops on
    # restarts and during added time, so minute lookup is ambiguous.
    result = {}
    sample = -1
    previous = None
    events = re.compile(r'^\[[^\]\n]+\]\[\s*(\d+)\][^\n]*?(?:YFAI44 frame (\[[\d,-]+\])|Tracing Screenshot "(Fixture\d+)")', re.M)
    for event in events.finditer(log):
        render, row, photo = event.groups()
        render = int(render)
        if row:
            sample += 1
            assert json.loads(row) == frames[sample]
            previous = render
        elif previous is not None and photo in photos:
            # The output log displays just the final three digits.
            delay = (render - previous) % 1000
            if delay <= 3:
                assert photo not in result
                result[photo] = [sample, delay]
    assert sample + 1 == len(frames)
    return result


def engine(folder, key, title):
    log = (folder/'season.log').read_text(errors='replace')
    setup = re.findall(r'YFAI44 setup ([0-9 ]+)',log)
    players = re.findall(r'YFAI44 player (\d+) (\S+) (\d+) (\d+) (.+)',log)
    assert len(setup)==1 and len(players)==22 and [int(p[0]) for p in players]==list(range(22))
    raw=re.findall(r'YFAI44 attributes (\d+) (\[[0-9,\-]+\])',log)
    if raw:
        assert [int(i) for i,_ in raw]==list(range(22))
        profiles=read_attributes(line for _,line in raw)
        assert all(int(record[3])==profile[0] for record,profile in zip(players,profiles))
    else:
        # Legacy standalone traces recorded just the player's vision at kickoff.
        profiles=[[int(record[3])] for record in players]
    boards=[formations.get(tuple(p[1] for p in players[i:i+11]),'自定站位') for i in (0,11)]
    cfg = list(map(int,setup[0].split()))
    assert cfg[0] == 2027 and cfg[3] == 0
    frames = read_frames(key, re.findall(r'YFAI44 frame (\[[0-9,\-]+\])',log),143)
    duration = int(next(iter(re.findall(r'YFAI44 duration (\d+)',log)), '2'))
    if key in ('standard','final'):
        assert duration == (10 if key=='final' else 8) and len(frames) >= 525*duration
    perf = json.loads((folder/'performance.json').read_text())
    assert perf['score'] == '-'.join(map(str,frames[-1][3:5])) and perf['minutes'] == 90
    assert "ProbeServer skipped" in log and "YFUseStarterDB" in log
    assert 'Marking Job Queue overflow' not in log and 'was not found in shader map' not in log
    assert 'Using default material instead' not in log
    assert all((folder/'season'/f'{im}.png').exists() for im in perf['captures'])
    label = f"主队 · {styles[cfg[1]]}　客队 · {styles[cfg[2]]}"
    photos = screenshot_samples(log, frames, perf['captures'])
    marks[key]['photos'] = {name:dict(sample=i+1,renderGap=gap) for name,(i,gap) in photos.items()}
    # Curated ranges belong to this one trace only. Never transfer captions
    # to a later game that happens to use the same seed or minute.
    clips = []
    notes = folder/'highlights.json'
    if notes.is_file():
        guide = json.loads(notes.read_text())
        if guide['logSha256'] == hashlib.sha256((folder/'season.log').read_bytes()).hexdigest():
            clips = guide['episodes']
            for clip in clips:
                assert 1 <= clip['start'] < clip['end'] <= len(frames)
                assert clip['title'] and clip['explanation']
    return dict(key=key, title=title, photos=photos, clips=clips, players=[[p[4].strip(),p[1],int(p[2])] for p in players],
                label=label, frames=frames, cfg=cfg, performance=perf, duration=duration,
                profiles=profiles, boards=boards)


if (out/'performance.json').exists() and (out/'season.log').exists():
    other = out/'first_game'
    paired = (other/'season.begin').exists() and (out/'season.begin').read_bytes() != (other/'season.begin').read_bytes()
    overlay['ue'] = engine(out, 'ue', '短场复测' if paired else 'UE 实机')
    if paired:
        overlay['first'] = engine(other, 'first', '短场首测')
        assert overlay['first']['cfg']==overlay['ue']['cfg'], 'mismatch in team settings'
        assert overlay['first']['players']==overlay['ue']['players'], 'different on-field roster'
for key,title in [('standard','8 分钟实机'),('final','10 分钟实机')]:
    folder = out/(key+'_game')
    if (folder/'performance.json').exists() and (folder/'season.log').exists():
        long_game = engine(folder, key, title)
        if 'ue' in overlay:
            assert long_game['cfg']==overlay['ue']['cfg'], 'mismatch in team settings'
            assert long_game['players']==overlay['ue']['players'], 'different on-field roster'
        overlay = {key:long_game, **overlay}
for name in ('transitions','regular','forecast','pressure','outlets','flow'):
    record = out/(name+'.json')
    if record.exists():
        summary[name] = json.loads(record.read_text())
matchup=out/'checks'/'matchup'/'matches.json'
if matchup.is_file():
    report=json.loads(matchup.read_text())
    assert report['matches']==report['blocks']*4==180
    assert all(row['n']==180 for row in report['formations'].values())
    summary['matchup']=report
if (out/'checks'/'keeper'/'trace.csv').exists() and 'pressure' in summary:
    with (out/'checks'/'keeper'/'trace.csv').open() as f:
        traces=list(csv.DictReader(f))
    expected=summary['pressure']['mixed']['current']
    danger=[t for t in traces if int(t['duration'])==6 and int(t['danger'])]
    if len(danger)==expected['danger'] and expected.get('dangerBeforeRelease',expected['interrupted'])==sum(int(t['freed'])==0 for t in danger):
        summary['interrupted']=len(danger)-sum(int(t['freed']) for t in danger)
names = [[p[-1].replace('_',' '),p[4],int(p[5])] for p in squad if p[0]=='433' and p[1] in ('100','101')]
assert len(names) == 22
profile_file=out/'frames/profiles.txt'
profiles=read_attributes(profile_file.read_text().splitlines()) if profile_file.exists() else []
for n in (4,0,1,2,3,-1):
    key = 'old' if n<0 else 'v'+str(n)
    lines = (out/'frames'/(key+'.txt')).read_text().splitlines()
    frames = read_frames(key, lines, 116 if n<0 else 143)
    mode = 'legacy' if n<0 else 'current' if n==4 else 'styles'
    with (out/(mode+'.csv')).open() as f:
        rows = [r for r in csv.DictReader(f) if r['seed']=='2027' and int(r['variant'])==(n if 0<=n<4 else 0)]
    assert len(rows)==2
    assert frames[-1][3:5] == [int(r['goals']) for r in rows]
    assert frames[-1][10:16] == [int(r[k]) for r in rows for k in ('passes','complete','shots')], key
    overlay[key] = dict(key=key,title='改造前' if n<0 else styles[n],players=names,frames=frames,profiles=profiles if n>=0 else [],
                        boards=['4-3-3','4-3-3'],label='曼联 · 4-3-3　阿森纳 · 4-3-3')

data = json.dumps(dict(games=overlay,stats=summary),ensure_ascii=False,separators=(',',':')).replace('<',r'\u003c')
template = (tools/'board.html').read_text()
assert template.count('/* MATCH_DATA */')==1
(out/'index.html').write_text(template.replace('/* MATCH_DATA */',data))
(out/'episodes.json').write_text(json.dumps(marks,indent=2,ensure_ascii=False)+'\n')
print('Built',out/'index.html','with',sum(m['frames'] for m in marks.values()),'recorded samples')
