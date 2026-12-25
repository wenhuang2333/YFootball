"""Check complete matches, paired fixtures and directional tactical responses."""
import csv
import json
import math
import re
import sys
from pathlib import Path
from statistics import mean

root = Path(sys.argv[1])
if sys.argv[2:]==['flow']:
    from statistics import median
    output={}
    for version in ['before','after']:
        with (root/'checks'/f'flow-{version}.csv').open() as f:
            rows=[{k:list(map(int,v.split())) if k=='delays' else int(v)
                   for k,v in row.items()} for row in csv.DictReader(f)]
        games=[(x['seed'],x['minutes'],x['flip']) for x in rows]
        assert games==[(10177153+19739*k,m,f) for k in range(10)
                       for m in (6,8,10,12,15) for f in range(2)]
        for x in rows:
            assert 0<=x['outlets']<=x['prepared']<=x['eligible']<=x['completed']
            assert 0<=x['finalScan']<=x['prepared'] and x['noChase']==0
            assert x['eligible']==len(x['delays'])+x['lost']
            assert x['largeTurns']<=x['reversals']
        def describe_play(group):
            totals={k:sum(x[k] for x in group) for k in
                    ('active','live','reversals','largeTurns','races','noChase','completed','cycles','eligible',
                     'prepared','outlets','finalScan','lost','shots','goals','offsides')}
            lag=sorted(x for row in group for x in row['delays'])
            n=len(group)
            return dict(matches=n,totals=totals,
                        playerMinutes=round(totals['active']/3600,2),
                        reversalsPerPlayerMinute=round(3600*totals['reversals']/totals['active'],4),
                        maxAlternatingPasses=max(x['longest'] for x in group),
                        decisionMedian=round(median(lag)/60,3),
                        decisionP95=round(lag[math.ceil(.95*len(lag))-1]/60,3),
                        liveMinutes=round(totals['live']/3600,2),
                        shotsPerLiveMinute=round(totals['shots']*3600/totals['live'],3),
                        goalsPerLiveMinute=round(totals['goals']*3600/totals['live'],3))
        output[version]={str(m):describe_play([x for x in rows if x['minutes']==m])
                         for m in (6,8,10,12,15)}
        output[version]['all']=describe_play(rows)
        print(version,output[version]['all'])
    (root/'flow.json').write_text(json.dumps(output,indent=2)+'\n')
    sys.exit(0)

if sys.argv[2:]==['outlets']:
    # Cases are paired at fixture level. A different pass can change the rest
    # of the game, so compare counts per match as well as per attempted pass.
    sample={}
    pairing=None
    for tag in ('standard','current'):
        with (root/'checks'/f'outlets-{tag}.csv').open() as f:
            rows=[{k:int(v) for k,v in row.items()} for row in csv.DictReader(f)]
        assert len(rows)==192
        fixtures=[(r['seed'],r['flip'],r['team'],r['style']) for r in rows]
        assert pairing is None or pairing==fixtures
        pairing=fixtures
        for i,r in enumerate(rows):
            assert r['seed']==5177191+31727*(i//4) and r['team']==i%2 and r['flip']==(i//2)%2
            assert r['highSafetyCut']<=r['highSafety']<=r['ground']<=r['livePass']
            assert r['highSafetyCut']<=r['earlyCut']<=r['ground']
            assert r['retained']+r['danger']+r['dead']<=r['deep'] and r['cleared']+r['groundExit']<=r['deep']
        sums={k:sum(x[k] for x in rows) for k in list(rows[0])[4:]}
        def rate(a,b):return round(100*sums[a]/sums[b],3)
        rates=dict(completion=rate('completed','passes'),quickInterception=rate('earlyCut','ground'),
                   confidentInterception=rate('highSafetyCut','highSafety'),
                   danger=rate('danger','deep'),clearance=rate('cleared','deep'),
                   retain=rate('retained','deep'))
        sample[tag]=dict(matches=len(rows)//2,totals=sums,percent=rates,
                         noShot=sum(r['shots']==0 for r in rows))
        print(tag, sample[tag])
    (root/'outlets.json').write_text(json.dumps(sample,indent=2)+'\n')
    sys.exit(0)

if sys.argv[2:] in (['transitions'],['regular']):
    from statistics import stdev
    name=sys.argv[2]
    minutes,first_seed=(10,15723817) if name=='regular' else (8,2713409)
    with (root/'checks'/(name+'.csv')).open() as f:
        rows=[{k:float(v) if k.endswith('XG') else int(v) for k,v in row.items()}
              for row in csv.DictReader(f)]
    assert len(rows)==200
    for i,row in enumerate(rows):
        assert row['seed']==first_seed+16699*(i//2) and row['flip']==i%2
        assert row['home']==rows[i^1]['away']
        assert 0<row['bothCover']<=row['contested']<row['live']
        assert row['turnovers']==row['press']+row['recover']+row['other']
        assert row['turnovers']==row['homeChanges']+row['awayChanges']
        assert row['touchChanges']==row['homeLast']+row['awayLast']
    totals={k:round(sum(r[k] for r in rows),4) for k in rows[0] if k not in ('seed','flip','home','away')}
    outcome={}
    for field in ('Goals','Shots','Pass','XG','Changes','Last'):
        # Compare the average margin in each pair, sharing the same opponents,
        # weather, lineups and random seed. Do not treat successive steps as IID.
        diff=[r['home'+field]-r['away'+field] for r in rows]
        pair=[(x+y)/2 for x,y in zip(diff[::2],diff[1::2])]
        m=mean(pair)
        se=stdev(pair)/math.sqrt(len(pair))
        outcome[field]=dict(home=round(totals['home'+field]/len(rows),4),
                            away=round(totals['away'+field]/len(rows),4),
                            difference=round(m,4),pairedSE=round(se,4))
    # Keep the tail visible. A single large margin says little about a
    # systematic advantage until the two sides have also traded places.
    margins = [r['homeGoals']-r['awayGoals'] for r in rows]
    results = dict(homeWins=sum(x>0 for x in margins), draws=margins.count(0), awayWins=sum(x<0 for x in margins),
                   homeByFourOrMore=sum(x>=4 for x in margins), awayByFourOrMore=sum(x<=-4 for x in margins),
                   marginCounts={str(n):margins.count(n) for n in sorted(set(margins))})
    assert results['homeWins']+results['draws']+results['awayWins']==len(rows)
    final=dict(minutes=minutes,matches=len(rows),pairs=len(rows)//2,totals=totals,perMatch=outcome,results=results)
    (root/(name+'.json')).write_text(json.dumps(final,indent=2)+'\n')
    print('all', totals)
    print('paired differences',outcome)
    sys.exit(0)

if sys.argv[2:]==['forecast']:
    from collections import defaultdict
    from statistics import median
    series=defaultdict(list)
    with (root/'checks'/'forecast.csv').open() as f:
        for p in csv.DictReader(f):
            series[p.pop('kind')].append({k:int(v) for k,v in p.items()})
    assert set(series)=={'free','ground','duel','air','rebound','level','challenger'}
    assert {p['seed'] for p in series['free']}=={821917+i*13649 for i in range(108)}
    def outcomes(seq,label,offset):
        calls=[p for p in seq if p[label]>=0]
        elapsed=[(p['closed']-p[offset])/60 for p in calls]
        # Compare the two heuristics with exactly the same information cutoff.
        other='last' if offset=='opened' else 'lastAtCall'
        changed=[p for p in calls if p[label]!=p[other]]
        early=[p for p in calls if p['closed']-p[offset]>=15]
        return dict(called=len(calls),pending=len(seq)-len(calls),correct=sum(p[label]==p['winner'] for p in calls),
                    last=sum(p['last']==p['winner'] for p in calls),
                    simultaneous=sum(p[other]==p['winner'] for p in calls), reversals=len(changed),
                    early=dict(n=len(early),
                               medianLead=round(median([(p['closed']-p[offset])/60 for p in early]),3) if early else None,
                               correct=sum(p[label]==p['winner'] for p in early),
                               simultaneous=sum(p[other]==p['winner'] for p in early)),
                    correctReversals=sum(p[label]==p['winner'] for p in changed),
                    medianLead=round(median(elapsed),3) if elapsed else None)
    output={}
    for name, records in series.items():
        for p in records:
            assert 0<p['opened']<p['closed'] and -1<=p['edge']<=1 and 0<=p['last']<=1
            assert (p['call']==p['signal']==-1) or p['opened']<=p['signal']<p['closed']
            assert p['lastAtCall'] in ((-1,) if p['signal']<0 else (0,1))
            assert p['signal']!=p['opened'] or p['lastAtCall']==p['last']
            assert p['edge']<0 or (p['signal']==p['opened'] and p['edge']==p['call'])
        settled=[p for p in records if p['winner']>=0]
        a,b=outcomes(settled,'edge','opened'),outcomes(settled,'call','signal')
        assert b['called']>0 and (name!='level' or a['called']==0)
        output[name]=dict(starts=len(records),stopped=len(records)-len(settled),initial=a,firstEdge=b)
        if name=='challenger':
            assert all(r['holder']>=0 and r['edge']==1-r['holder']//11 for r in records)
            assert a==b and a['pending']==0
        if name=='duel':
            for key, selection in (('uncertain',lambda r:r['edge']<0),
                                   ('shielded',lambda r:r['edge']==r['holder']//11)):
                group=[r for r in settled if selection(r)]
                output[name][key]=dict(n=len(group),lost=sum(r['winner']!=r['holder']//11 for r in group))
        print(name, 'settled',len(settled), 'first edge', b)
    (root/'forecast.json').write_text(json.dumps(output,indent=2)+'\n')
    sys.exit(0)

if sys.argv[2:]==['pressure']:
    pressure = {}
    with (root/'checks'/'keeper'/'trace.csv').open() as trace:
        recorded=list(csv.DictReader(trace))
    assert all(int(entry['duration']) in (2,6) for entry in recorded)
    for case, minutes in [('short',2),('mixed',6)]:
        pairs={}
        for version in ('first','current'):
            with (root/'checks'/f'{case}-{version}.csv').open() as f:
                rows=[{k: float(v) if k=='closest' else int(v) for k,v in item.items()}
                      for item in csv.DictReader(f)]
            assert len(rows)==192
            for i, row in enumerate(rows):
                assert (row['seed'], row['team'], row['minutes']) == (7043 + i//2*9929, i%2, minutes)
                assert row['ownFirst'] + row['danger'] <= row['interrupted'] + row['released'] <= row['saves']
                assert 0 <= row['complete'] <= row['passes']
                if 'ticks' in row:
                    assert row['ticks'] > 0
                    for column in ('ticks','firstAddedSec','secondAddedSec'):
                        assert row[column]==rows[i^1][column]
                    assert (row['firstAddedSec']<0)==(row['secondAddedSec']<0)
            pairs[version]=rows
        assert all(all(a[k]==b[k] for k in ('seed','minutes','team','style'))
                   for a,b in zip(*pairs.values()))
        def describe_saves(rows):
            totals={k:sum(r[k] for r in rows)
                    for k in ('saves','released','interrupted','ownFirst','danger','clearances')}
            return {**totals, 'teams':len(rows), 'noShot':sum(r['shots']==0 for r in rows),
                    'noShotPossession':sum(r['style']==0 and r['shots']==0 for r in rows),
                    'noShotLong':sum(r['style']==1 and r['shots']==0 for r in rows),
                    'dangerPct':round(100*totals['danger']/max(1,totals['saves']),2)}
        pressure[case]={k:describe_saves(v) for k,v in pairs.items()}
        a,b=pressure[case].values()
        for version,items in pairs.items():
            if 'ticks' not in items[0]:continue
            from statistics import median
            games=items[::2]
            ticks=[x['ticks'] for x in games]
            summary=dict(minTicks=min(ticks),medianTicks=median(ticks),maxTicks=max(ticks))
            if games[0]['firstAddedSec']>=0:
                added=[x[k] for x in games for k in ('firstAddedSec','secondAddedSec')]
                assert min(added)>=0
                summary.update(medianAddedSec=median(added),maxAddedSec=max(added),
                               halvesOver45Minutes=sum(value>45*60 for value in added))
            pressure[case][version]['clock']=summary
        shots=[x for x in recorded if int(x['duration'])==minutes and int(x['danger'])]
        assert len(shots)==b['danger']
        for record in pairs['current']:
            assert sum(int(x['seed'])==record['seed'] and int(x['team'])==record['team']
                       for x in shots)==record['danger']
        assert all(int(x['player'])//11!=int(x['team']) and float(x['range'])<=23 and
                   0<=int(x['flightTicks'])<120 for x in shots)
        b['dangerBeforeRelease']=sum(int(x['freed'])==0 for x in shots)
        assert b['dangerBeforeRelease']<=b['interrupted']
        assert a['saves'] and b['saves'] and b['dangerPct'] < a['dangerPct']
        print(case,pressure[case])
    (root/'pressure.json').write_text(json.dumps(pressure,indent=2)+'\n')
    sys.exit(0)

series = dict(current=(48, 1, 6), styles=(24, 4, 6), matrix=(12, 9, 6), levels=(12, 7, 6),
              knobs=(16, 8, 6), league=(48, 1, 6), standard=(8, 1, 8), long=(4, 1, 15),
              legacy=(48, 1, 6), matched=(48, 1, 6))
results = {}
counts = {}
times = {}
max_diff = 0
for name, (seeds, variants, minutes) in series.items():
    with (root / (name + '.csv')).open() as f:
        rows = [{key: float(value) for key, value in row.items()} for row in csv.DictReader(f)]
    assert len(rows) == seeds * variants * 2, (name, len(rows))
    counts[name] = len(rows) // 2
    results[name] = rows
    clock = (root / (name + '.time')).read_text()
    run = re.search(r'(\d+) matches / (\d+) steps / ([.\d]+) seconds / ([.\d]+) us', clock)
    assert run and int(run[1]) == counts[name], (name, clock)
    times[name] = dict(steps=int(run[2]), seconds=float(run[3]), step_us=float(run[4]))
    for i, row in enumerate(rows):
        assert all(math.isfinite(v) for v in row.values())
        assert (row['seed'], row['variant'], row['team'], row['mins']) == (
            2027 + 3343 * (i // (variants * 2)), (i // 2) % variants, i % 2, minutes)
        if name in ('legacy', 'matched') or not row.get('clockTicks'):
            assert minutes*3500 <= row['ticks'] <= minutes*3700
        else:
            # The live-only counter cannot include restart presentation.
            assert row['clockTicks'] >= 3600*minutes
            assert 0 < row['ticks'] == row['clockTicks'] - row['deadOnClock']
            assert row['clockTicks'] == rows[i^1]['clockTicks']
        if name in ('legacy', 'matched'):
            continue
        assert 0 <= row['complete'] <= row['passes'] and 0 <= row['sot'] <= row['shots'], (name, i)
        assert 0 <= row['support'] <= row['alert'] <= row['ticks'] and row['even'] <= row['contested']
        assert 0 <= row['noChaser'] <= row['free'] and row['scannedOptions'] <= row['preScan']
        if i % 2 == 0:
            other = rows[i+1]
            for k in ('unsettledSec', 'turnovers', 'ticks', 'aerial', 'contested', 'body', 'free', 'spill'):
                assert row[k] == other[k], (name, i, k)
            assert row['held'] + other['held'] + row['free'] == row['ticks']
            elapsed = row['retainedSec'] + other['retainedSec'] + row['unsettledSec']
            gap = abs(elapsed - row['ticks'] / 60)
            max_diff = max(max_diff, gap)
            # A restart can enter live play before its first timed physics tick.
            assert gap < 0.35 + 0.007 * minutes, (name, i, elapsed, gap)

def describe(rows):
    def avg(key):
        return mean(r[key] for r in rows)

    def ratio(a, b, mul=100):
        return mul * avg(a) / max(1e-9, avg(b))

    raw = dict(passes=avg('passes'), completed=avg('complete'), accuracy=ratio('complete', 'passes'),
               chain=avg('longest'), three=avg('chains3'), shots=avg('shots'), goals=avg('goals'),
               onTarget=avg('sot'), xg=avg('xg'), aerialPasses=avg('lob'), crosses=avg('cross'),
               back=avg('back'), through=avg('through'), switches=avg('switches'), cutbacks=avg('cutbacks'),
               wide=ratio('wide', 'held'), high=ratio('high','held'), width=ratio('widthSum', 'held', 1),
               regroup=ratio('counterPress', 'ticks'), highRegains=avg('highRegains'),
               interceptions=avg('intercepts'), fouls=avg('fouls'), offsides=avg('offsides'),
               passDistance=ratio('passDistance', 'passCount', 1), carry=avg('carry1s'), skills=avg('skills'),
               returnPct=100*avg('returns')/max(1,avg('returns')+avg('third')),
               crowd=ratio('crowd','held'), idle=ratio('idle', 'ticks'), free=ratio('free', 'ticks'),
               maxIdle=max(r['maxIdle'] for r in rows) / 60,
               unsettled=ratio('unsettledSec', 'ticks', 6000), confirmedChanges=avg('turnovers'),
               body=ratio('body', 'ticks'), aerial=ratio('aerial', 'ticks'), loose=ratio('loose','ticks'),
               contested=ratio('contested','ticks'), even=ratio('even','ticks'), rebound=ratio('spill','ticks'),
               support=ratio('support', 'alert'), noChaser=ratio('noChaser','free'), preScan=ratio('preScan','passing'),
               scanExit=ratio('scannedOptions','preScan'), secondsPerTouch=ratio('held','receives',1/60),
               regenX=ratio('regainX','regains',1))
    return {k: round(v, 3) for k,v in raw.items()}

def group(mode):
    return [describe([r for r in results[mode] if r['team'] == 0 and r['variant'] == v])
            for v in range(series[mode][1])]

summary = {key: describe(values) for key, values in results.items()}
groups = {key: group(key) for key in ('styles','knobs','levels','matrix')}
new = [key for key in results if key not in ('legacy','matched')]
for a, b in zip(results['current'], results['legacy']):
    assert all(a[k] == b[k] for k in ('seed','board','club','team','mins'))
current = summary['current']
legacy = summary['legacy']
short, long, fast, wing = groups['styles']
knobs = groups['knobs']
# Directional comparisons, not prescribed scorelines or target win rates.
assert current['accuracy'] > legacy['accuracy'] and current['chain'] > legacy['chain']
assert current['idle'] < legacy['idle']
assert long['aerialPasses'] > short['aerialPasses'] and short['accuracy'] > long['accuracy']
assert wing['width'] > short['width'] and wing['crosses'] > short['crosses']
assert fast['regroup'] > long['regroup']
assert knobs[7]['width'] > knobs[6]['width']
assert knobs[3]['regroup'] > knobs[2]['regroup']
assert current['contested'] > 0 and current['body'] > 0 and current['aerial'] > 0
assert current['support'] > 90 and current['confirmedChanges'] > 0
stats = (root / 'checks' / 'scenarios.log').read_text()
checks = re.search(r'(\d+) checks, 0 failed', stats)
assert checks
matched = [(x, y) for x,y in zip(results['legacy'],results['matched']) if x != y]
all_new = sum(counts[s] for s in new)
sample = {**summary, 'by': groups, 'counts': counts, 'timings': times, 'matches': all_new,
          'maxClockError': round(max_diff,4), 'checks': int(checks[1]),
          'otherStrikeChanges': len(matched),
          'steps': sum(times[s]['steps'] for s in new)}
(root / 'summary.json').write_text(json.dumps(sample, indent=2, ensure_ascii=False)+'\n')
for key in ('legacy','matched','current','league','standard','long'):
    row = summary[key]
    print(f"{key:>9}  {counts[key]:3} games   {row['passes']:6.2f} passes   {row['accuracy']:6.2f}%   "
          f"longest {row['chain']:5.2f}   {row['shots']:5.2f} shots   {row['goals']:4.2f} goals   "
          f"{row['idle']:5.2f}% stationary")
print('New simulations:', all_new, 'steps:', sample['steps'], 'max clock difference (s):', sample['maxClockError'])
print('Matched strike variation, differing team rows:',len(matched))
for key in ('styles','knobs'):
    for i,row in enumerate(groups[key]):
        print(key,i,' '.join(f"{f}={row[f]:.2f}" for f in
             ('accuracy','aerialPasses','width','crosses','regroup','high','secondsPerTouch')))

