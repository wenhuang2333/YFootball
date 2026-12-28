"""From the project root. Read-only on inputs. Positive x faces the attacked goal."""
from argparse import ArgumentParser
from collections import Counter, defaultdict
import csv
from itertools import groupby
import json
import math
from pathlib import Path
import random
import statistics

# Physical ball events use the same numbers throughout MatchEvents.h. Negative
# rows are observer snapshots, never injected into the match.
CLAIM, SECURE, ADJUST, ENTRY, LAW = -1, -2, -3, -4, -5
PASS, CLEAR, HEADER, TRAP, BLOCK, SQUEEZE, GOAL, TOUCH = 1, 2, 5, 10, 12, 13, 22, 28
DEFLECTION = {12, 14, 16, 17, 19, 20}
CONTACT = set(range(1, 20)) | {TOUCH}
BREAK = {22, 23, 24, 26}
LIVE = {1, 2}
MIRROR = ('seed', 'club', 'board', 'field', 'tier', 'style')
TEAMS = ('goals', 'shots', 'sot', 'xg', 'passes', 'complete', 'fouls', 'offsides', 'corners',
         'tackles', 'clearances', 'penalties', 'yellow', 'red', 'disallowed')
TICKS = ('hold', 'support', 'crowded', 'contact', 'free', 'screen', 'second', 'bodies')


def rows(path):
    with path.open(encoding='utf8') as f:
        for raw in csv.DictReader(f):
            yield {k: float(v) if '.' in v else int(v) for k, v in raw.items()}


def box(e):
    return 36 <= e['x'] <= 52.5 and abs(e['y']) <= 20.16


def attacking(e):
    return e['actor'] >= 0 and e['actor'] // 11 == e['att']


def subsequent(game, i, ticks, reverse=False):
    e = game[i]
    indexes = range(i-1, -1, -1) if reverse else range(i+1, len(game))
    for j in indexes:
        n = game[j]
        if n['phase'] != e['phase'] or n['half'] != e['half'] or abs(n['step']-e['step']) > ticks:
            break
        if n['kind'] in BREAK:
            break
        if n['kind'] not in (ADJUST, LAW):
            yield j, n


def open_play(e):
    return e['shot'] in LIVE


def count_game(teams, events, clips, locations=None):
    key = teams[0]['key']
    c = Counter(matches=1)
    for t in teams:
        assert t['key'] == key and not t['alarm'] & 128
        assert 0 <= t['sot'] <= t['shots'] and 0 <= t['complete'] <= t['passes']
        for name in TEAMS + TICKS:
            c[name] += t[name]
        for name in TICKS[1:]:
            if name not in ('free', 'contact', 'second'):
                assert t[name] <= t['hold']
        assert t['second'] <= t['free']
    c['keeperAlert'] = int(bool(teams[0]['alarm'] & 32))
    c['stuck'] = int(bool(teams[0]['alarm'] & 8))
    c['stale'] = int(bool(teams[0]['alarm'] & 16))
    prev = sid = 0
    launches, goals = {}, set()
    impact = set()
    for i, e in enumerate(events):
        k = e['kind']
        assert e['key'] == key and prev <= e['step'] <= teams[0]['duration']
        assert all(math.isfinite(e[field]) for field in ('x', 'y', 'z', 'xg'))
        prev = e['step']
        if e['shot']:
            assert e['id'] > sid and e['actor'] >= 0
            launches[e['id']] = e
            sid = e['id']
        if k == GOAL and e['id'] and not e['detail']:
            goals.add(e['id'])
        if k == ADJUST:
            c['adjustment'] += e['detail']
        if k == BLOCK and e['id'] and not attacking(e):
            impact.add(e['id'])
    assert c['shots'] == len(launches) + c['adjustment'], (key, c['shots'], len(launches), c['adjustment'])
    assert len(goals) <= c['goals']
    crowded_sequences = set()
    per_phase = Counter()
    counted_until = {}
    arrived_until = {}

    def candidate(kind, e, score, pre=225, post=150):
        clips[kind].append(dict(key=key, at=e['step'], actor=e['actor'], event=e['kind'], team=e['att'],
                                earliest=max(1, e['step']-pre), latest=min(teams[0]['duration'],e['step']+post),
                                merit=round(score, 4), goal=int(e['id'] in goals and e['shot'] in LIVE)))

    for i,e in enumerate(events):
        k, shot, team = e['kind'], e['shot'], e['att']
        if k == ENTRY:
            c['entries'] += 1
        # A clean first pass need not be a safe exit. Count both the first
        # stable touch and any later shot until play stops, at most four seconds.
        if k in (PASS,CLEAR) and e['actor'] in (0,11) and e['set'] in (0,4):
            own=e['actor']//11
            c['gkOut'] += 1
            first=None
            lost=False
            hit=False
            for _,n in subsequent(events,i,240):
                if n['kind']==SECURE:
                    if first is None:
                        first=n['actor']//11
                        c['gkFirst'] += first==own
                    if n['actor']//11!=own and n['att']!=own and n['x']>=29.5:
                        lost=True
                if n['shot'] and n['actor']//11!=own:
                    c['gkShot'] += 1
                    c['gkAfter'] += first==own
                    c['gkGoal'] += n['id'] in goals
                    hit=True
            c['gkDanger'] += hit
            c['gkLoss'] += lost
        if k == HEADER and not shot and box(e) and attacking(e):
            c['headLay'] += 1
        if k == CLEAR and not e['set'] and e['x'] >= 24 and attacking(e) and e['actor']%11:
            c['clearForward'] += 1
        if k == CLEAR and box(e) and not attacking(e) and e['actor']%11:
            c['clearDef'] += 1
        if k == SQUEEZE and box(e):
            c['duel'] += 1
            candidate('squeeze', e, min(e['nearA'], e['nearD'])+.2*e['attackers'])
        if k == TOUCH:
            c['cushion'] += 1
            assert e['shot'] == 0
            retained = 0
            for j, n in subsequent(events,i,180):
                if n['kind'] == SECURE:
                    if n['actor'] // 11 == e['actor'] // 11:
                        c['headKeep'] += 1
                        retained = 1
                        c['headSelf'] += n['actor'] == e['actor']
                    break
            candidate('head',e,3*retained+int(box(e)),175,210)
        if k == PASS and not e['set'] and attacking(e) and e['actor']%11 and e['x'] >= 18:
            local = box(e)
            c['insidePass'] += local
            for j, n in subsequent(events, i, 180):
                if n['kind'] not in CONTACT:
                    continue
                if (n['kind'] in (TRAP, HEADER, TOUCH) and box(n) and n['att'] == team and
                        n['actor']//11 == team and e['actor'] != n['actor']):
                    c['insideHit' if local else 'entryPass'] += 1
                    cut = local and e['x']-n['x'] >= 1 and abs(e['y'])-abs(n['y']) >= 3
                    square = local and abs(e['x']-n['x']) < 3 and abs(e['y']-n['y']) >= 3
                    c['cutHit'] += cut
                    c['squareHit'] += square and not cut
                    arrive = None
                    if n['shot'] in LIVE:
                        arrive = n
                    else:
                        for _, u in subsequent(events,j,150):
                            if u['kind'] in CONTACT or u['kind'] == CLAIM and u['actor'] != n['actor']:
                                if u['actor'] == n['actor'] and open_play(u) and box(u) and u['att']==team:
                                    arrive = u
                                break
                    if arrive:
                        c['insideShot' if local else 'entryShot'] += 1
                        if local:
                            c['quick'] += int(arrive['step']-n['step']<=45)
                        name = 'cut' if cut else 'square' if local else 'through'
                        delay = arrive['step'] - e['step']
                        candidate(name,e,min(arrive['nearD'],3)+max(.0,1-delay/180)
                                  +2*int(arrive['id'] in goals)+.14*arrive['attackers'],150,delay+105)
                    if local:
                        for _, nxt in subsequent(events, j, 150):
                            if nxt['kind'] == SECURE:
                                c['insideStable'] += nxt['actor'] == n['actor'] and box(nxt)
                                break
                            if nxt['kind'] in CONTACT:
                                break
                elif local and n['actor']>=0 and n['actor']//11!=team:
                    c['cutOut'] += 1
                break
        if k in DEFLECTION and box(e):
            c['deflect'] += 1
            if k==BLOCK and not attacking(e):
                c['allBlocks'] += 1
                candidate('block',e, min(e['nearA'], e['nearD']) + int(bool(e['id']))*3)
            for _, n in subsequent(events,i,180):
                if n['kind'] == SECURE:
                    c['defendFirst' if n['actor']//11!=team else 'attackFirst'] += 1
                    break
        # A crowded shot need not cause a scramble. Require an actual loose
        # contact, both teams close to it and a different player's next touch
        # with the ball still in the area. Count a burst of rebounds only once.
        burst = (e['half'],e['phase'],team)
        if (k in DEFLECTION or k==SQUEEZE) and box(e):
            for j,n in subsequent(events,i,150):
                if n['att']!=team or not box(n) or n['kind'] in (SECURE,CLAIM):
                    break
                if n['kind'] not in CONTACT:
                    continue
                if n['actor']<0 or n['actor']==e['actor'] or n['step']<=e['step']:
                    break
                attack=attacking(n)
                # At a parry the players may be ten metres away. Measure
                # the race at the landing spot as a separate, overlapping
                # population. Do not add it to the close-contact count.
                if n['nearA'] and n['nearD'] and e['step']>arrived_until.get(burst,-1):
                    arrived_until[burst]=e['step']+150
                    c['arrived']+=1
                    c['arriveAttack' if attack else 'arriveDefend']+=1
                    quick=attack and open_play(n)
                    if attack and n['kind']==TRAP:
                        for _,end in subsequent(events,j,75):
                            if end['kind'] in (SECURE,CLAIM) and end['actor']!=n['actor']:
                                break
                            if end['kind'] in CONTACT:
                                quick=end['actor']==n['actor'] and open_play(end) and box(end)
                                break
                    c['arriveShot']+=quick
                    score=min(n['nearA'],n['nearD'])+.5*int(k in (16,17))+.5*int(quick)
                    candidate('chase',n,score,n['step']-e['step']+115,146)
                if not e['nearA'] or not e['nearD'] or e['step']<=counted_until.get(burst,-1):
                    break
                c['scrap']+=1
                c['scrapAttack' if attack else 'scrapDefend']+=1
                c['scrapShot']+=attack and open_play(n)
                counted_until[burst]=e['step']+150
                score=min(e['nearA'],e['nearD'])+min(n['nearA'],n['nearD'])+.5*int(k in (BLOCK,SQUEEZE))
                candidate('scrap' if attack else 'sweep',e,score,130,n['step']-e['step']+135)
                break
        if not open_play(e):
            continue
        assert attacking(e)
        if locations is not None:
            locations.append([e['x'],e['y'],shot,int(e['id'] in goals),int(box(e))])
        c['open'] += 1
        c['openGoals'] += int(e['id'] in goals)
        c['openXG'] += e['xg']
        c['foot'] += shot == 1
        c['header'] += shot == 2
        c['long'] += math.hypot(52.5-e['x'], e['y']) >= 20 and shot == 1
        if not box(e):
            if shot==1 and abs(e['y'])<14 and e['x']<33:
                candidate('range',e,2*int(e['id'] in goals) + e['xg']-.25*e['nearD'])
            continue
        c['in'] += 1
        c['inFoot'] += shot == 1
        c['inGoals'] += e['id'] in goals
        c['inHead'] += shot == 2
        c['six'] += e['x'] >= 47 and abs(e['y']) <= 9.16
        c['ten'] += math.hypot(52.5-e['x'],e['y']) <= 10
        c['inBlocked'] += e['id'] in impact
        if e['x']>=42.5 and abs(e['y'])<=5.5:
            c['frontFoot']+=shot==1
            c['frontHead']+=shot==2
            c['frontMarked']+=e['nearD']>0
            c['frontBlocked']+=e['id'] in impact
        if shot==1:
            # Separate being close behind from screening a lane to goal.
            c['line'] += bool(e['line'])
            c['lineClose'] += e['gap']<.55
            c['keeperPassed'] += e['gx']<e['x']-.35 or e['gout']
            if e['x']>=44:
                c['deep']+=1
                c['deepGoals']+=e['id'] in goals
                c['deepXG']+=e['xg']
                if abs(e['y'])>max(6,52.5-e['x']):
                    c['tight']+=1
                    # The base of the triangle is the open mouth of the goal.
                    # A keeper already bypassed or sent off is a separate case.
                    if e['gout'] or e['gx']<e['x'] or e['x']>=52.5:
                        c['tightPassed']+=1
                    else:
                        along=(e['gx']-e['x'])/(52.5-e['x'])
                        c['offAngle']+=abs(e['gy']-(1-along)*e['y'])>3.66*along
                    c['tightGoals']+=e['id'] in goals
                    c['tightXG']+=e['xg']
                    keeper=next((n for _,n in subsequent(events,i,110)
                                 if n['id']==e['id'] and n['kind'] in (14,15,16,17,18,19)),None)
                    c['tightContact']+=bool(keeper)
                    if keeper:
                        candidate('angle',e,abs(e['y'])/10+int(keeper['kind']==17)+int(not e['line']))
                    elif e['id'] in goals:
                        candidate('miss',e,abs(e['y'])/10+int(e['line']>0))
        c['inPressure'] += e['nearD']>=1
        c['inNumbers'] += e['attackers']>=3 and e['defenders']>=3
        c['inDuel'] += min(e['nearA'],e['nearD'])>=2
        c['unmarked'] += int(e['nearD']==0)
        if shot==2:
            candidate('header',e,2*int(e['id'] in goals)+int(e['nearD']>0)+e['xg'])
        if min(e['nearA'],e['nearD'])>=2:
            candidate('press',e,e['nearA']+e['nearD']+e['xg'])
        # Count the attempt once even when a save follows a block. A new pass,
        # a defender securing the ball, or a dead ball ends this rebound window.
        for j,n in subsequent(events,i,240,True):
            if n['att']!=team or n['shot'] or n['kind'] in (PASS, CLEAR, HEADER, TOUCH):
                break
            if n['kind']==SECURE and n['actor']//11!=team:
                break
            if n['kind']==ENTRY and n['actor']==e['actor']:
                c['fromRun']+=1
                candidate('drive',e,int(e['id'] in goals)+min(2,e['nearD'])+e['xg'],e['step']-n['step']+148,120)
                break
            if n['kind'] in DEFLECTION and box(n):
                # Non-shot crosses and clearances can also hit a defender,
                # a keeper or the frame of goal. They are a different pattern.
                origin=launches.get(n['id'])
                if not origin or origin['actor']//11!=team or origin['phase']!=e['phase']:
                    c['otherRepeat']+=1
                    break
                c['secondShot']+=1
                c['savedShot']+=n['kind'] in (14,16,17,19)
                c['blockedShot']+=n['kind']==BLOCK
                c['secondGoals']+=int(e['id'] in goals)
                crowds = min(e['nearA'],e['nearD'])
                candidate('follow',e,crowds+int(e['id'] in goals)+.5*(n['kind']==17),
                          e['step']-n['step']+147,120)
                break
        per_phase[e['phase']]+=1
        if per_phase[e['phase']]>=2:
            crowded_sequences.add(e['phase'])
    c['multi'] = len(crowded_sequences)
    assert c['arriveShot']<=c['arriveAttack'] and c['arrived']==c['arriveAttack']+c['arriveDefend']
    assert c['scrapShot']<=c['scrapAttack'] and c['scrap']==c['scrapAttack']+c['scrapDefend']
    c['dry'] = int(c['in']==0)
    c['dryFoot'] = int(c['inFoot']==0)
    return c

# Per match except where a denominator is supplied. Sum the two home/away
# legs before estimating the paired standard error of a difference.
def metric(name, label, denom='matches', mul=1):
    return name,label,denom,mul


STATS = [
    metric('inFoot','禁区内脚射占比','foot',100), metric('inFoot','禁区内脚射'),
    metric('outside','禁区外脚射'), metric('long','至少 20 米的脚射'),
    metric('in','禁区内射门，含头球'), metric('ten','距球门中心不超过 10 米的射门'),
    metric('six','小禁区内射门'), metric('inHead','禁区内头球攻门'), metric('dryFoot','无禁区内脚射场次','matches',100),
    metric('frontFoot','门前中路脚射'),metric('frontHead','门前中路头球攻门'),
    metric('frontMarked','门前中路攻门时四米内有外场对手'),metric('frontBlocked','门前中路攻门后被对方封堵'),
    metric('deep','门线前 8.5 米内的区内脚射'), metric('deepGoals','其中进球'),metric('deepXG','其中预期进球'),
    metric('tight','其中小角度脚射'),metric('tightGoals','小角度脚射进球'),metric('tightXG','小角度脚射预期进球'),
    metric('tightContact','小角度脚射后门将触球'),metric('offAngle','小角度脚射时门将站在射门夹角外'),
    metric('tightPassed','小角度脚射时球更靠近门线或门将已离场'),metric('keeperPassed','起脚时球比门将更靠近门线或门将已离场'),
    metric('line','区内脚射时有外场守方封门心方向'),metric('lineClose','其中距射门点至门心连线不足 0.55 米'),
    metric('entries','同一人带球进禁区'), metric('fromRun','带入后本人射门'),
    metric('insidePass','禁区内出球'), metric('insideHit','禁区内传到队友'), metric('insideStable','接应者在区内控稳'),
    metric('cutHit','倒三角传到队友'), metric('squareHit','横传传到队友'),
    metric('insideShot','禁区内传到后由接应者射门'), metric('quick','其中 0.75 秒内起脚'),
    metric('entryPass','禁区外传给区内队友'), metric('entryShot','区外传入后由接应者射门'),
    metric('headLay','禁区内头球做给队友的尝试'), metric('clearForward','越过中线 24 米后的解围动作'), metric('cushion','头球卸到身前'),
    metric('headKeep','卸球后本方先控稳'),metric('headSelf','卸球者本人先控稳'),
    metric('hold','进攻方禁区内持球秒数','matches',1/60),metric('support','至少三名进攻队员在内的持球秒数','matches',1/60),
    metric('screen','进攻持球且区内有盯人任务的秒数','matches',1/60),
    metric('inNumbers','射门时攻守各至少三人在区内'), metric('inPressure','射手四米内有外场对手'),
    metric('unmarked','射手四米内无外场对手'), metric('inDuel','四米内双方各至少两人的射门'),
    metric('bodies','持球时四米内双方各至少两人的秒数','matches',1/60),
    metric('contact','禁区身体对抗秒数','matches',1/60), metric('duel','对脚把球挤出'),
    metric('inBlocked','区内起脚后被对方封堵'), metric('allBlocks','区内防守方挡球，含传球'), metric('cutOut','区内出球被对方先碰'),
    metric('clearDef','本方禁区解围'), metric('deflect','区内反弹或折射事件'), metric('free','区内无人控制的松散球与反弹球秒数','matches',1/60),
    metric('second','双方同时接近松散球与反弹球秒数','matches',1/60), metric('attackFirst','反弹后进攻方先控稳'),
    metric('defendFirst','反弹后防守方先控稳'), metric('multi','同一活球段至少两脚区内射门'),
    metric('scrap','禁区内双方近身争二点'),metric('scrapAttack','其中进攻方下一触'),metric('scrapDefend','其中防守方下一触'),
    metric('scrapShot','其中下一触直接射门'),
    metric('arrived','下一触球时双方赶到二点'),metric('arriveAttack','其中进攻方先触球'),
    metric('arriveDefend','其中防守方先触球'),metric('arriveShot','其中直接或停下后 1.25 秒内攻门'),
    metric('secondShot','区内直接补射'), metric('savedShot','其中扑救或击球后补射'),
    metric('blockedShot','其中封堵后补射'), metric('secondGoals','补射得分'),
    metric('otherRepeat','非本方射门反弹后直接攻门'),
    metric('goals','总进球'), metric('shots','官方总射门'), metric('sot','射正'), metric('xg','总预期进球'),
    metric('open','运动战射门'), metric('openGoals','运动战起脚后进球'),metric('openXG','运动战单脚预期进球','open'),
    metric('inGoals','禁区内起脚后进球'), metric('passes','官方传球尝试'), metric('complete','完成率','passes',100),
    metric('tackles','抢断'), metric('corners','角球'), metric('fouls','犯规'), metric('penalties','判给点球'),
    metric('offsides','越位'), metric('yellow','黄牌'), metric('red','红牌'), metric('disallowed','取消进球'),
    metric('gkOut','门将运动战出球及门球'), metric('gkFirst','其中本方先控稳','gkOut',100),
    metric('gkLoss','出球后四秒内对方在我方纵深 23 米内控稳','gkOut',100),
    metric('gkDanger','出球后四秒内被射门的出球比例','gkOut',100),
    metric('gkShot','出球后四秒内被射门'), metric('gkAfter','其中本方先控稳后被射门'),
    metric('gkGoal','其中被射门得分'), metric('keeperAlert','出现门将近区失权提示的场次','matches',100),
    metric('stuck','出现静球无人认领提示的场次','matches',100),metric('stale','出现连续回传提示的场次','matches',100),
]


def inspect_sides(teams, series, groups):
    # A team contributes only its own attempts. These subdivisions overlap.
    # They let us spot a formation or opponent that still cannot get inside.
    for t in teams:
        which=t['team']
        shots=[e for e in series if e['shot']==1 and e['actor']//11==which]
        own=[e for e in shots if box(e)]
        rival=teams[1-which]['club']
        row=dict(teams=1,foot=len(shots),inside=len(own),noInside=int(not own),
                 deep=sum(e['x']>=44 for e in own),close=sum(min(e['nearA'],e['nearD'])>=2 for e in own))
        for what in ('team','club','style','board','field','tier'):
            groups[what,str(t[what])].update(row)
        groups['opponents','-'.join(map(str,sorted((t['club'],rival))))].update(row)


def collect(folder, count, offset, grid, locations=None, sides=None):
    teams = list(rows(folder/'area.csv'))
    assert len(teams) == count*4
    groups = iter(groupby(rows(folder/'events.csv'), key=lambda e:e['key']))
    pairs = defaultdict(Counter)
    clips = defaultdict(list)
    by_match = {}
    for g in range(count*2):
        two = teams[2*g:2*g+2]
        key, stream = next(groups)
        for t,team in enumerate(two):
            assert team['seed']==offset + (0 if grid else 5013377) + (g//2)*13649
            assert key == team['seed'] + (g%2) and team['team']==t
            assert all(team[k]==teams[(g*2+t)^3][k] for k in MIRROR)
        assert two[0]['club']!=two[1]['club']
        series = list(stream)
        c = count_game(two, series, clips, locations)
        if sides is not None:
            inspect_sides(two,series,sides)
        c['outside'] = c['foot']-c['inFoot']
        pairs[two[0]['seed']].update(c)
        by_match[key]=c
    assert next(groups,None) is None
    assert len(pairs)==count and all(s['matches']==2 for s in pairs.values())
    if grid and count>=15:
        assert len({tuple(sorted((a['club'],b['club']))) for a,b in zip(teams[::2],teams[1::2])})==15
    for field in ('area','events'):
        path=folder/'sample'/(field+'.csv')
        with (folder/(field+'.csv')).open('rb') as file:
            sample=path.read_bytes()
            assert sample and file.read(len(sample))==sample
    headers = sorted({k for record in by_match.values() for k in record})
    with (folder/'matches.csv').open('w',encoding='utf8',newline='') as file:
        w=csv.writer(file)
        w.writerow(['key',*headers])
        w.writerows([key,*[rec[k] for k in headers]] for key,rec in by_match.items())
    return pairs,teams,clips


def calculate(left, right):
    n=len(left)
    assert left.keys()==right.keys() and n>=2
    def totals(data):
        c=Counter()
        for s in data.values():
            c.update(s)
        return c
    a,b=map(totals,(left,right))
    metrics=[]
    for num,label,den,mul in STATS:
        def ratio(summary):
            return summary[num]*mul/summary[den]
        def residual(x,summary):
            return (x[num]*mul-ratio(summary)*x[den])*(n/summary[den])
        delta=ratio(b)-ratio(a)
        paired=[residual(right[seed],b)-residual(left[seed],a) for seed in left]
        error=1.96*statistics.stdev(paired)/math.sqrt(n)
        metrics.append({'id':num,'label':label,'before':ratio(a),'after':ratio(b),'delta':delta,
                        'lo':delta-error,'hi':delta+error,'per':den,'factor':mul,
                        'oldTotal':a[num],'newTotal':b[num],'oldDen':a[den],'newDen':b[den]})
    return metrics


TOPICS = {
    'through':('送进禁区','起脚前看接应者和最后一名后卫的位置。球到脚时观察他是顺势射门，还是先调整一步。'),
    'cut':('倒三角接射','看防守者能否同时限制持球人和落后半步的接应者。注意球落到谁脚下。'),
    'square':('门前短传','传球和接球都发生在禁区。观察门将移动后露出的角度，以及防守者回身的时间。'),
    'drive':('带球突入','从第一次进区前看起。观察球员有没有空间继续向前，或应该早一点分球。'),
    'header':('争顶攻门','观察进攻队员如何靠近落点，守门员有没有机会提前摘球。'),
    'block':('防守封线','实际碰球后球路才会改变。慢放检查第二防守者的站位和第一步。'),
    'follow':('二点补射','从第一次扑挡或击中门框看到下一脚射门。观察球权、最近触球者和补位。'),
    'chase':('同时赶到反弹落点','从扑挡或折射前看起，球改变方向后双方都来到第二个落点。观察谁先碰到球，队友有没有封住另一条路线。'),
    'scrap':('门前混战，进攻方先碰球','球被挤出、挡出或弹回时，附近有双方外场队员。看进攻方如何迎上第二点。碰到球未必能控稳。'),
    'sweep':('门前混战，防守方先碰球','观察守方先碰到第二点之后，对方是否还能继续施压。看门将、补位者和最近接应人的移动。'),
    'press':('人群中起脚','射门瞬间，球的四米内双方各至少两人。看是否有人堵住自己的队友。'),
    'squeeze':('对脚挤球','双方同时伸脚，球被挤出。留意下一位真正接到球的球员。'),
    'angle':('小角度扑救','看门将是否在球离脚前守住近柱。离脚后检查球从哪一侧接近、门将是否触到球，以及球有没有脱手。'),
    'miss':('小角度失守','这个回合门将未能碰到射门。复核前移时机和远角空隙，也看盯人者是否只顾跟跑。'),
    'head':('头球卸向身前','头球没有被记为传球。观察落地后能否先于对手赶到。'),
    'range':('保留远射','复查球员身前有没有继续带球或斜传的可能。远射也可能是一次次优选择。'),
}


def select(clips, teams):
    examples=[]
    used=set()
    names={t['key']:[] for t in teams}
    for t in teams:
        names[t['key']].append([t['club'],t['board'],t['style']])
    def add(tag, item, sample):
        used.add(item['key'])
        title,body=TOPICS[tag]
        ref=tag if sample=='代表片段' else tag+'-sample'
        examples.append(dict(item,title=title,body=body,ref=ref,sample=sample,id=len(examples)+1,teams=names[item['key']]))
    for tag in TOPICS:
        ranked=sorted(clips[tag],key=lambda e:-e['merit'])
        if not ranked:continue
        pick=next((e for e in ranked if e['key'] not in used),ranked[0])
        add(tag,pick,'代表片段')
    # Draw from the remaining clips of each type without looking at the outcome.
    rng=random.Random(64003)
    for tag in ['drive','through','press','scrap','sweep','chase','follow','range']:
        pool=[i for i in clips[tag] if i['key'] not in used]
        if pool:add(tag,rng.choice(pool),'同类随抽')
    return examples


def analyze(root, pairs, offset, grid):
    maps=[[],[]]
    sides=[defaultdict(Counter),defaultdict(Counter)]
    versions=[collect(root/name, pairs, offset, grid, maps[i], sides[i]) for i,name in enumerate(('before','after'))]
    assert all(all(a[k]==b[k] for k in MIRROR + ('team','key')) for a,b in zip(versions[0][1],versions[1][1]))
    metrics=calculate(versions[0][0],versions[1][0])
    with (root/'delta.csv').open('w',encoding='utf-8-sig',newline='') as file:
        writer=csv.DictWriter(file,fieldnames=list(metrics[0]))
        writer.writeheader()
        writer.writerows(metrics)
    assert sides[0].keys()==sides[1].keys()
    with (root/'contexts.csv').open('w',encoding='utf-8-sig',newline='') as file:
        writer=csv.writer(file)
        names=('foot','inside','deep','close','noInside')
        writer.writerow(['factor','value','teamGames',*['old_'+k for k in names],*['new_'+k for k in names],
                         'old_percent','new_percent','change_pp'])
        for kind in sorted(set(g[0] for g in sides[0])):
            for n,field in enumerate(('oldTotal','newTotal')):
                rows_for_kind=[v for k,v in sides[n].items() if k[0]==kind]
                assert sum(v['teams'] for v in rows_for_kind)==4*pairs
                assert sum(v['inside'] for v in rows_for_kind)==next(m[field] for m in metrics if m['id']=='inFoot')
        for key in sorted(sides[0]):
            a,b=sides[0][key],sides[1][key]
            assert a['teams']==b['teams']
            rates=[100*r['inside']/r['foot'] if r['foot'] else None for r in (a,b)]
            delta=None if None in rates else rates[1]-rates[0]
            writer.writerow([*key,a['teams'],*[r[k] for r in (a,b) for k in names],*rates,delta])
    picks=select(versions[1][2],versions[1][1])
    # One pre-change long attempt makes the old behaviour inspectable.
    prior=versions[0][2].get('range',[])
    if prior:
        old=random.Random(612).choice(prior)
        info=[[t['club'],t['board'],t['style']] for t in versions[0][1] if t['key']==old['key']]
        picks.append(dict(old,ref='before',title='改前的远射',body='从改前禁区外起脚的回合中抽取。观察持球人能看到的接应位置。',sample='改前随抽',id=len(picks)+1,teams=info))
    for title in ('before','after'):
        jobs=[p for p in picks if (p['sample']=='改前随抽')==(title=='before')]
        (root/(title+'.txt')).write_text(''.join('{} {} {} {} {}\n'.format(p['id'],p['key'],p['at'],p['earliest'],p['latest']) for p in jobs))
    for i,field in enumerate(('oldTotal','newTotal')):
        assert len(maps[i])==next(m[field] for m in metrics if m['id']=='open')
        assert sum(p[2]==1 and p[4] for p in maps[i])==next(m[field] for m in metrics if m['id']=='inFoot')
    data={'pairs':pairs,'offset':offset,'grid':grid,'metrics':metrics,'clips':picks,'maps':maps}
    (root/'review.json').write_text(json.dumps(data,ensure_ascii=False,indent=2))
    print(len(picks),'clips. Counts per match, paired difference and approximate interval')
    for m in metrics:
        print('%s  %.3f → %.3f  (%+.3f, %.3f … %.3f)'%(m['label'],m['before'],m['after'],m['delta'],m['lo'],m['hi']))


def render(root):
    data=json.loads((root/'review.json').read_text())
    assert data['clips']
    total=0
    for clip in data['clips']:
        path=root/'frames'/(str(clip['id'])+'.jsonl')
        with path.open() as inp:
            frames=[json.loads(line) for line in inp]
        assert [f[0] for f in frames]==list(range(clip['earliest'],clip['latest']+1))
        assert all(len(f)==26 and len(f[23])==22 and -1<=f[10]<=21 for f in frames)
        anchor=frames[clip['at']-clip['earliest']]
        assert any(e[0]==clip['event'] and e[1]==clip['actor'] for e in anchor[24]), (clip,anchor[24])
        clip['frames']=frames
        total+=len(frames)
    page=Path(__file__).with_name('areaReview.html').read_text()
    payload=json.dumps(data,ensure_ascii=False,separators=(',',':')).replace('</','<\\/')
    assert page.count('__AREA_DATA__')==1
    (root/'index.html').write_text(page.replace('__AREA_DATA__',payload))
    print(len(data['clips']),'verified clips,',total,'frames')


if __name__=='__main__':
    parser=ArgumentParser()
    parser.add_argument('root',type=Path)
    parser.add_argument('action',choices=['analyze','render'])
    parser.add_argument('--pairs',type=int,default=150)
    parser.add_argument('--offset',type=int,default=68000000)
    parser.add_argument('--dev',action='store_true')
    args=parser.parse_args()
    if args.action=='analyze':
        analyze(args.root,args.pairs,args.offset,not args.dev)
    else:
        render(args.root)
