"""Read-only match review. All fractions are from matched games or the same actual shots."""
from pathlib import Path
from collections import Counter, defaultdict
import argparse
import csv
import json
import math
import statistics
import random
import re
import sys

def records(file):
    with file.open(encoding='utf8', newline='') as src:
        result = [{k: float(x) for k, x in row.items()} for row in csv.DictReader(src)]
    assert all(math.isfinite(x) for row in result for x in row.values())
    return result

def who(row):
    return int(row['key']), int(row['team'])

def controlled(row):
    return row['stable'] >= 0 and row['stable'] // 11 == row['team']

def touched(row):
    return row['actor'] >= 0 and row['actor'] // 11 == row['team']

def mean(values):
    values = list(values)
    return statistics.mean(values) if values else None

def pct(n,d):
    return round(100*n/d, 3) if d else None

def score(shots):
    """Compare both formulae on the same shot origins, without feeding them back into play."""
    def previous(row):
        if row['kind'] == 3:
            return .76
        distance = row['distance']
        delta = math.hypot(max(.5, abs(52.5-row['x'])), row['y'])
        aperture = min(1., max(.1, math.atan2(7.32,delta)/.8))
        return min(.92, max(.01, .02+.78*math.exp(-.105*max(0,distance-4))*aperture))

    def quality(predict):
        probs = [(predict(row), row['goal']) for row in shots]
        bins = []
        for i in range(10):
            part = [(p,g) for p,g in probs if i <= 10*p < i+1]
            bins.append(dict(n=len(part), predicted=sum(p for p,g in part), goals=sum(g for p,g in part)))
        return dict(total=sum(p for p,g in probs), brier=mean((p-g)**2 for p,g in probs),
                    calibration=sum(abs(b['predicted']-b['goals']) for b in bins)/len(shots), bins=bins)
    return dict(n=len(shots), goals=sum(s['goal'] for s in shots), old=quality(previous),
                new=quality(lambda s:s['xg']))

def events(group):
    n=len(group)
    return dict(n=n,touched=sum(touched(p) for p in group),stable=sum(controlled(p) for p in group),
                danger=sum(p['lostNear']>=0 for p in group),
                against=sum(p['shotAgainst']>=0 for p in group),shots=sum(p['shotFor']>=0 for p in group),
                out=sum(p['event']==23 for p in group), goalsAgainst=sum(p['goalAgainst']>=0 for p in group),
                touchPct=pct(sum(touched(p) for p in group),n),
                stablePct=pct(sum(controlled(p) for p in group),n),dangerPct=pct(sum(p['lostNear']>=0 for p in group),n))

class Series:
    def __init__(self, folder, pairs, offset):
        self.name=folder.name
        sample=folder/'sample'
        if sample.exists():
            for p in sample.glob('*.csv'):
                head=p.read_bytes()
                with (folder/p.name).open('rb') as stream:
                    assert stream.read(len(head))==head, (p,'two-game prefix')

        def read(name):
            return records(folder/(name+'.csv'))
        self.teams = read('teams')
        self.passages = read('passages')
        self.routes = read('routes')
        self.bends = read('bends')
        for r in self.bends:
            assert r['actor']!=r['next'] and r['actor']//11==r['team']==r['next']//11
            assert r['toX']<r['line'] and 0<=r['eta']<=.67
        self.depth = [r for r in self.routes if r['choice'] in (6,8) and
                      r['line']>=5 and r['targetX']>r['line']+.5]
        self.floated = [r for r in self.depth if r['choice']==8]
        self.met = [r for r in self.depth if r['actor']==r['to'] and
                    r['event'] in (5,10,28) and r['endX']>r['line']+.5]
        self.choices = read('choices')
        self.shots = read('shots')
        self.goals = read('goals')
        turns=read('turns')
        self.checks=[p for p in turns if p['kind']==1]
        self.distant=[p for p in turns if p['kind']==2]
        assert len(turns)==len(self.checks)+len(self.distant)
        assert all(p['distance']>=14 and 0<p['elapsed']<=15 for p in self.distant)
        assert all(p['actor']//11==p['team'] for p in turns)
        self.voids = read('voids')
        self.lines = read('lines')
        self.steps = [r for r in self.lines if r['signal']==1]
        self.flags = [r for r in self.lines if r['signal']==2]
        self.sight = read('sight')
        assert all(r['actor']//11 == r['to']//11 == r['team'] and 0 <= r['angle'] <= 180 and r['seen'] >= -1
                   for r in self.sight)
        self.glanced = [r for r in self.sight if r['behind'] and 0<=r['seen']<20 and not r['returning']]
        self.quickBack = [r for r in self.sight if r['angle']>120 and r['dist']>10 and not r['returning'] and
                          r['age']<19 and r['gap']<4]
        self.actions = read('actions')
        self.restarts = read('restart')
        self.stills = read('stationary')
        self.wins = read('wins')
        self.spills = [r for r in self.wins if r['holder'] < 0]
        assert Counter(who(row) for row in self.wins) == Counter({who(r):int(r['tackles']) for r in self.teams})
        assert all(0 <= r['delay'] <= 120 and -1<=r['stable']<22 for r in self.wins)
        self.pursuit = read('pursuit')
        for row in self.pursuit:
            assert row['current']!=row['old'] and row['current']//11==row['team']==row['old']//11
            if row['reversal']:
                assert row['current']==row['previous'] and 0<row['elapsed']<=12
        self.alerts = read('alerts')
        self.keys = {}
        self.pairs, self.offset = pairs, offset
        assert len(self.teams) == pairs*4
        for i,r in enumerate(self.teams):
            j,swap,t=i//4,i//2%2,i%2
            seed=offset+5013377+j*13649
            assert (r['key'],r['seed'],r['team'])==(seed+swap,seed,t)
            self.keys[who(r)] = r
            assert 0 <= r['complete'] <= r['passes'] and 0<=r['sot']<=r['shots']
            assert 0 < r['clock'] and 0 <= r['goals']
            assert not int(r['alarms']) & (1<<7), ('event ring',r)
            if swap:
                for key in ['board','style','tier','seed']:
                    assert self.teams[i^3][key] == r[key]
        assert len(self.keys) == len(self.teams)
        ids={(s['key'],s['id']) for s in self.shots+self.voids}
        assert len(ids)==len(self.shots)+len(self.voids)
        assert all(s['kind']==3 and s['voidAt']>=s['step'] for s in self.voids)
        own=Counter(who(g) for g in self.goals if g['ownGoal'])
        self.credit_errors=[]
        flags=Counter(who(r) for r in self.flags)
        for t in self.teams:
            key,team=who(t)
            saves=self.keys[key,1-team]['save']
            if t['sot']!=t['goals']-own[key,team]+saves:
                self.credit_errors.append((int(key),int(team),t['sot'],t['goals'],own[key,team],saves))
            assert flags[key,team]==t['offsides'],(key,team,flags[key,team],t['offsides'])
        if self.name=='after':
            assert not self.credit_errors, self.credit_errors[:8]
        shots=Counter(who(r) for r in self.shots)
        goal_counts=Counter(who(r) for r in self.goals)
        for r in self.goals:
            assert r['addedShot'] in (0,1)
            shots[who(r)]+=r['addedShot']
        for t in self.teams:
            assert shots[who(t)]==t['shots'] and goal_counts[who(t)]==t['goals'], t
        linked=Counter((g['key'],g['team'],g['id']) for g in self.goals if g['linked'])
        assert linked==Counter((s['key'],s['team'],s['id']) for s in self.shots if s['goal'])
        assert len({(s['key'],s['id']) for s in self.shots})==len(self.shots)
        for r in self.passages:
            assert who(r) in self.keys and int(r['from'])//11==r['team']
            assert 0<=r['observed']<=240
            assert r['after']<=r['observed'] and r['lostNear']<=r['observed']
        for s in self.shots:
            assert .009<=s['xg']<=.921 and s['goal'] in (0,1)
        assert sum(s['goal'] for s in self.shots)<=sum(t['goals'] for t in self.teams)
        self.open = [p for p in self.passages if p['restart']==0 and p['from']%11]
        self.keepers = [p for p in self.passages if p['from']%11==0]
        self.diagonal = [p for p in self.open if p['action']==7]
        self.through = [p for p in self.open if p['action']==6]
        self.guards = [p for p in self.open if p['x']>18]
        self.behind = [r for r in self.routes if r['choice']==6 and r['actor']==r['to'] and
                       r['event']==10 and r['endX']>r['line']+.5]

    def report(self):
        n=len(self.teams)
        def total(name):
            return sum(t[name] for t in self.teams)
        actions=Counter(int(r['action']) for r in self.actions)
        shots=self.shots
        shots_open=[r for r in shots if r['kind']==0]
        gks=self.keepers
        summary = dict(creditErrors=self.credit_errors, voids=len(self.voids), steps=len(self.steps),
                       matches=n//2,goals=total('goals')/n,shots=total('shots')/n,on=total('sot')/n,
                       accuracy=pct(total('complete'),total('passes')),passes=total('passes')/n,offsides=total('offsides')/n,
                       contests=total('contactTicks')/60/n,regroup=total('guardTicks')/60/n,
                       corners=total('corners')/n,shortCorners=total('shortCorner')/n,
                       directFK=total('directFK'),penalty=total('pk'),teamXG=total('xg')/n,
                       tackles=len(self.wins)/n,openAfter=len(self.spills)/n,looseWins=len(self.spills),
                       reclaimed=sum(controlled(w) for w in self.spills),
                       lostWins=sum(w['stable']>=0 and not controlled(w) for w in self.spills),
                       carries=actions[1]/n,shield=actions[2]/n,takeOn=actions[3]/n,
                       doubleSkill=sum(r['near']>=2 and r['action']==3 for r in self.actions)/n,
                       fouls=total('fouls')/n,headers=sum(r['kind']==1 for r in shots)/n,
                       far=pct(sum(r['distance']>=20 for r in shots_open),len(shots_open)),
                       widePass=events(self.diagonal),throughPass=events(self.through),
                       cross=events([p for p in self.open if p['action']==9]),
                       cutback=events([p for p in self.open if p['action']==10]),
                       deep=len(self.behind)/n,deepCount=len(self.behind),
                       starts=len(self.bends),depthAttempts=len(self.depth),depthFirst=len(self.met),
                       lifted=len(self.floated),liftFirst=sum(r['choice']==8 for r in self.met),
                       keepers=events(gks),liveKeeper=events([p for p in gks if p['restart']==0]),
                       goalKick=events([p for p in gks if p['restart']==4]),
                       corner=events([p for p in self.passages if p['restart']==3]),
                       throws=events([p for p in self.passages if p['restart']==2]),
                       cover=pct(sum(p['guards']>=2 for p in self.guards),len(self.guards)),
                       loose=pct(sum(t['unsettled'] for t in self.teams),sum(t['stable']*2+t['unsettled'] for t in self.teams)),
                       checks=len(self.checks)/n,distant=len(self.distant)/n,
                       reassign=len(self.pursuit)/n,
                       returns=sum(r['reversal'] for r in self.pursuit)/n,
                       aerialReturns=sum(r['reversal'] for r in self.pursuit if r['kind']==6)/n,
                       stills=sum(p['ticks']>=48 for p in self.stills),
                       longestStill=max([p['ticks']/60 for p in self.stills]+[0]),
                       alerts=dict(Counter(int(p['flag']) for p in self.alerts)),
                       shotGoals=sum(int(r['goal']) for r in shots),extraShots=sum(int(r['addedShot']) for r in self.goals),
                       ownGoals=sum(int(r['ownGoal']) for r in self.goals),
                       sightReads=len(self.sight),glanced=len(self.glanced),quickBack=len(self.quickBack),
                       checkedBack=sum(r['behind'] and 0<=r['seen']<20 for r in self.quickBack),
                       quality=score(shots),unlinkedGoals=total('goals')-sum(r['goal'] for r in shots))
        return summary

def pair_test(left,right):
    """Cluster by a seed and its home/away reversal, preserving both teams at once."""
    def by_seed(series):
        groups=defaultdict(Counter)
        def g(r):
            return groups[int(series.keys[who(r)]['seed'])]
        for t in series.teams:
            g(t)['teams']+=1
            for key in ['goals','shots','corners','passes','complete','offsides']:
                g(t)[key]+=t[key]
        for name,rows in [('gk',series.keepers),('diagonal',series.diagonal),('through',series.through)]:
            for p in rows:
                a=g(p)
                a[name]+=1
                a[name+'Stable']+=int(controlled(p))
                a[name+'Loss']+=int(p['lostNear']>=0)
        for p in series.behind:
            g(p)['beyond']+=1
        for p in series.guards:
            g(p)['attacking']+=1
            g(p)['covered']+=int(p['guards']>=2)
        for p in series.distant:
            g(p)['distant']+=1
        for p in series.pursuit:
            g(p)['reassign']+=1
            g(p)['returns']+=p['reversal']
        for p in series.shots:
            if p['kind']==0:
                g(p)['foot']+=1
                g(p)['long']+=int(p['distance']>=20)
        return groups
    lhs,rhs=by_seed(left),by_seed(right)
    assert set(lhs)==set(rhs)
    seeds=sorted(lhs)
    rng=random.Random(33921)
    metrics=[('goals','teams'),('shots','teams'),('corners','teams'),('complete','passes'),
             ('gkLoss','gk'),('gkStable','gk'),('diagonalStable','diagonal'),('throughStable','through'),
             ('distant','teams'),('returns','teams'),('reassign','teams'),('beyond','teams'),('covered','attacking'),('long','foot')]
    def draw(indices):
        def total(data):
            q=Counter()
            for i in indices:
                q.update(data[i])
            return q
        a,b=total(lhs),total(rhs)
        return {x:(1 if y=='teams' else 100)*(b[x]/b[y]-a[x]/a[y]) for x,y in metrics if a[y] and b[y]}
    samples=defaultdict(list)
    for _ in range(2000):
        for key,v in draw(rng.choices(seeds,k=len(seeds))).items():
            samples[key].append(v)
    result={}
    for k,v in draw(seeds).items():
        values=sorted(samples[k]); n=len(values)
        result[k]=dict(delta=v,lo=values[int(.025*n)],hi=values[min(n-1,int(.975*n))])
    return result

def select_clips(s):
    # Deterministic choices illustrate mechanisms. Rates use the entire series instead.
    picked=[]
    def pick(title,why,kind,group,rank=None,pre=165,post=210):
        def possible(row):
            return all(k['key']!=row['key'] or abs(k['at']-row['step'])>320 for k in picked)
        rows=sorted((r for r in group if possible(r)),key=rank or (lambda r:(r['key'],r['step'])))
        if not rows:
            return
        r=rows[0]
        key,at=int(r['key']),int(r['step'])
        team=int(r['team'] if 'team' in r else r['side'])
        actor=int(r.get('from',r.get('passer',r.get('actor',r.get('owner',-1)))))
        idx=len(picked)
        if kind in ('空中球','配合','后场','反例','转换'):
            anchor=dict(actor=actor, action=int(r.get('choice',r.get('action',-1))))
        else:
            anchor=dict(actor=actor)
        if kind=='斜跑':
            anchor.update(next=int(r['next']))
        if kind=='挑传':
            anchor.update(to=int(r['to']),line=r['line'],delay=int(r['delay']),touch=int(r['event']))
        if kind=='回看':
            anchor.update(to=int(r['to']),age=int(r['seen']))
        if kind=='越位':
            anchor.update(kick=int(r['release']),line=r['limit'],edge=r['edge'])
        if kind=='前提':
            anchor.update(until=int(r['release']))
        picked.append(dict(id=idx,title=title,theme=kind,hint=why,key=key,at=at,team=team,
                           seed=int(s.keys[key,team]['seed']),start=max(1,at-pre),end=at+post,anchor=anchor,
                           boards=[int(s.keys[key,k]['board']) for k in range(2)],
                           styles=[int(s.keys[key,k]['style']) for k in range(2)]))
    pick('穿过最后一道防线','出脚瞬间看跑动队员的位置。再看他接球时，比出脚那一刻的防线远了多少。','配合',
         [p for p in s.behind if p['endX']>26],lambda p:-min(8,p['endX']-p['line']))
    pick('挑过防线，谁先碰到球','橙线固定在起脚时的越位线。观察球上升时最近的拦截者，再看接应人是在空中还是在地面碰到球，能否把它留下。','挑传',
         [p for p in s.met if p['choice']==8 and 24<p['delay']<150 and p['event'] in (5,10,28)],
         lambda p:-min(7,p['endX']-p['line']),146,218)
    served={(p['key'],p['team'],p['passer'],p['to'],p['step']) for p in s.routes if p['choice'] in (4,6,8)}
    def goes(b):
        return any((b['key'],b['team'],b['next'],b['actor'],b['step']+i) in served for i in range(10,111))
    pick('先横移，再看中场的第一脚','球还在传向白圈球员，黄色环标出准备斜跑的队友。看他怎样在防线前侧找空间。下一传仍取决于实际接球、逼抢和出脚角度。','斜跑',
         [b for b in s.bends if b['eta']>.25 and abs(b['toY']-b['y'])>2 and b['step']>100],
         lambda b:(-goes(b),-b['eta']),98,230)
    pick('弱侧接住长传','看远端接球人何时减速，以及中路球员如何在球还没落地时保护身后。','空中球',
         [p for p in s.diagonal if controlled(p) and p['actor']==p['to'] and p['event']==10 and p['observed']>160],
         lambda p:-p['range'],185,247)
    pick('倒三角回做','持球人已进入底线附近。观察前点的牵制和身后第二名接应者。','配合',
         [p for p in s.open if p['action']==10 and p['shotFor']>0 and p['x']>=36 and controlled(p)])
    pick('持球人面对一名防守者','看防守者的重心和横向速度，随后观察突破方向、触球时机以及有无第二人补位。','一对一',
         [p for p in s.actions if p['action']==3 and p['near']==1 and p['x']>4 and p['gap']>1.6],
         lambda p:-abs(p['side']),96,151)
    pick('背身护球','持球队员这一步选择护球。留意对手的位置，随后判断他能否转身，还是要交给跟上的队友。','一对一',
         [p for p in s.actions if p['action']==2 and p['near']==1 and p['x']>=4],
         lambda p:abs(p['gap']-1.5),97,151)
    pick('断球后还有第二次争抢','球先被捅开，观察双方第一追球人和第二落点的保护者。看谁最终把球控制下来。','拼抢',
         [w for w in s.spills if w['event']==13 and w['actor']>=0 and w['delay']>=16 and
          w['stable']>=0 and not controlled(w)],lambda p:-p['delay'])
    pick('头球攻门','暂停在起跳前，对照落点、身前的防守队员和门将的站位。','射门',
         [r for r in s.shots if r['kind']==1],lambda r:(-r['goal'],r['key']),216,122)
    pick('门将控制第一落点','跟着第一点看门将是否出击，同时观察无人控制的空中球与接稳后的状态切换。','后场',
         [p for p in s.passages if p['event']==18 and p['actor']>=0 and p['actor']%11==0],
         lambda p:-p['wait'],108,276)
    pick('失去球权后的反抢','看第一名球员如何接近持球人、另一名球员如何封住出路。控稳前后分别观察双方阵形。','转换',
         [p for p in s.open if p['x']>20 and p['event']==10 and not touched(p) and not controlled(p)
          and 0<p['after']<98 and p['guards']>=2 and p['observed']>=200],post=240)
    pick('门将发起进攻','留意门将出脚前两名中卫的距离、对手的压迫方向以及出球后的第二脚。','后场',
         [p for p in s.keepers if p['restart']==4 and controlled(p) and p['lostNear']<0 and p['observed']>=220],
         lambda p:abs(p['range']-16),105,245)
    pick('角球的近点与后点','看主罚者出脚前队员的分工，随后观察是门将、进攻队员还是后卫先到。','定位球',
         [p for p in s.restarts if p['kind']==3 and p['vz']>1],pre=89,post=214)
    pick('角球短开','观察近端能否创造传中角度，以及防守队伍是否有人离开禁区跟出。','定位球',
         [p for p in s.restarts if p['kind']==3 and p['vz']<1],pre=89,post=265)
    pick('任意球直接攻门','对照人墙、露出的门角和射门后门将真正的反应方向。','定位球',
         [p for p in s.restarts if p['kind']==5 and p['action']==12],pre=95,post=156)
    pick('点球与门将预判','主罚者选择落点，门将先看身体线索。看球离脚后的第一步，再看球的实际飞行。','定位球',
         [p for p in s.restarts if p['kind']==6],pre=115,post=156)
    pick('近距离封堵','看球被挡下后，双方如何重新分配第一落点和后续补位。','射门',
         [r for r in s.shots if r['blocked']],pre=165,post=175)
    pick('扑救后的第二点','观察扑救方向和下一名争抢者。碰到球和真正解除危险有时间差。','射门',
         [r for r in s.shots if r['keeperContact'] in (16,17) and not r['goal']],pre=150,post=231)
    pick('门前失去球权','门将出球后四秒内，对手在门前 23 米内控稳。回看第一脚、接球队员身后的空间和补位。','反例',
         [p for p in s.keepers if p['lostNear']>=0],lambda p:(p['shotAgainst']<0,-p['pressure']),114,262)
    pick('长传转移未能接住','在高点暂停，看传球是否留足边线空间，接应者有没有提前冲过落点。','反例',
         [p for p in s.diagonal if p['event']==23 and not controlled(p)],pre=122,post=261)
    pick('先看身后，再接球','黄色扇面标出回看方向，黄圈标出最近约三分之一秒里从身侧看到的接应人。退回几帧，看他怎样在身体尚未转过来时找到下一传。','回看',
         [p for p in s.glanced if p['step']>140 and p['age']<18 and p['angle']>108 and p['dist']>9 and
          p['x']>-23 and p['seen']>p['age']+1],lambda p:-p['angle'],132,168)
    pick('弱侧先收一步','白圈标出远端跑动者。球权信号尚不稳定时，他先缩短步幅观察，再依据最新球路决定是否转身。','观察',
         [p for p in s.checks if 18<=p['distance']<34 and p['step']>166 and p['amount']>7],pre=124,post=188)
    pick('防线一起前提','看防守方何时发出前提指令，回放中用横向虚线跟踪身后空间。对手再次面向球门后，防线可能取消前提。','前提',
         [p for p in s.steps if p['step']>170],pre=116,post=154)
    pick('出脚与参与之间','先倒回传球的那一刻。橙线标出裁判在出脚时记录的越位线，球员参与进攻后才会触发判罚。','越位',
         [p for p in s.flags if 10<p['step']-p['release']<148 and p['edge']>p['limit']],lambda p:p['edge']-p['limit'],196,118)
    # Open-play sequences sampled without inspecting score, success, team,
    # action or finish. These give the viewer ordinary moves to judge first.
    sample_rng=random.Random(8613)
    selected=set()
    pool=[r for r in s.open if r['step']>246]
    sample_rng.shuffle(pool)
    for row in pool:
        if row['key'] in selected:
            continue
        n=len(picked)
        pick('普通回合 '+str(len(selected)+1),'先按原速看持球队员周围的空位。再打开跑动意图和争抢落点，观察队友是否给出了可用的传球路线。',
             '随抽',[row],pre=224,post=288)
        if len(picked)>n: selected.add(row['key'])
        if len(selected)==4:
            break
    return picked

def verified_clip(folder,item):
    path=folder/(str(item['id'])+'.jsonl')
    with path.open(encoding='utf8') as stream:
        frames=[json.loads(row) for row in stream]
    assert [f[0] for f in frames] == list(range(item['start'],item['start']+len(frames)))
    assert all(len(f)==26 and len(f[23])==22 for f in frames)
    ref=frames[item['at']-item['start']]
    # Exact actor and release tick must match the independent whole-match log.
    if item['theme']=='斜跑':
        a=item['anchor']
        plan=ref[22][item['team']]
        assert plan[26]==a['actor'] and plan[11]==a['next'] and ref[10]<0
    elif item['theme']=='挑传':
        a=item['anchor']
        assert any(e[0] in (1,2,4) and e[1]==a['actor'] for e in ref[24]),(item,ref[24])
        assert abs(ref[22][item['team']][6]*.01-a['line'])<=.02
        end=frames[item['at']-item['start']+a['delay']]
        assert any(e[0]==a['touch'] and e[1]==a['to'] for e in end[24])
    elif item['theme']=='回看':
        a=item['anchor']
        assert any(e[0]==a['actor'] and e[2]==a['to'] for e in ref[25])
        view=ref[22][item['team']]
        assert view[20]==a['actor'] and view[25] & (1<<(a['to']%11))
        glance=frames[item['at']-item['start']-a['age']][22][item['team']]
        assert glance[20]==a['actor'] and glance[23] and glance[25] & (1<<(a['to']%11))
    elif item['theme']=='观察':
        assert ref[23][item['anchor']['actor']][15]==1
    elif item['theme']=='前提':
        assert ref[22][item['team']][17]==item['anchor']['until']>item['at']
    elif item['theme']=='越位':
        assert any(e[1]==item['anchor']['actor'] and e[0]==26 for e in ref[24]),(item,ref[24])
        kick=frames[item['anchor']['kick']-item['start']]
        assert kick[0]==item['anchor']['kick']
        assert abs(kick[22][item['team']][6]-item['anchor']['line']*100)<1.1
    elif item['theme']=='拼抢':
        assert any(e[1]==item['anchor']['actor'] and e[0]==13 for e in ref[24]), (item,ref[24])
    elif item['theme']=='一对一':
        assert any(e[0]==item['anchor']['actor'] and e[1] in (2,3) for e in ref[25]), (item,ref[25])
    else:
        assert any(e[1]==item['anchor']['actor'] and e[0] in range(1,10) for e in ref[24]), (item,ref[24])
    item['frames']=frames

def trials(root):
    test = records(root/'restarts.csv')
    result=[]
    for case in range(9):
        rows=[r for r in test if r['case']==case]
        assert len(rows)>0 and len(rows)*9==len(test)
        assert len({(r['dir'],r['team']) for r in rows})==4
        assert len({r['style'] for r in rows})==5 and len({r['tier'] for r in rows})==7
        result.append(dict(n=len(rows),goals=int(sum(r['score'] for r in rows)),
                           shots=int(sum(r['shot'] for r in rows)),
                           modes=dict(Counter(int(r['choice']) for r in rows))))
    assert 4 in result[0]['modes'] and 9 in result[0]['modes']
    assert 12 in result[3]['modes'] and 12 not in result[5]['modes']
    assert set(result[6]['modes'])=={12}
    assert len({(int(r['targetY']),int(r['z'])) for r in test if r['case']==6})>=5
    outcome = (root/'principles.log').read_text()
    m=re.search(r'(\d+) principle checks, 0 failed', outcome)
    assert m
    return dict(cases=result,principles=int(m.group(1)),tested=len(test))

def main():
    a=argparse.ArgumentParser()
    a.add_argument('root',type=Path)
    a.add_argument('action',choices=['select','render'])
    a.add_argument('--pairs',type=int,default=64)
    a.add_argument('--offset',type=int,default=19000000)
    args=a.parse_args()
    root=args.root
    if args.action=='select':
        old=Series(root/'before',args.pairs,args.offset)
        new=Series(root/'after',args.pairs,args.offset)
        assert old.keys.keys()==new.keys.keys()
        for key in old.keys:
            for field in ['board','tier','seed','style']:
                assert old.keys[key][field]==new.keys[key][field]
        data = dict(before=old.report(),after=new.report(),intervals=pair_test(old,new),
                    checks=trials(root),pairs=args.pairs,offset=args.offset)
        (root/'summary.json').write_text(json.dumps(data,ensure_ascii=False,indent=2)+'\n')
        clips=select_clips(new)
        assert clips
        for clip in clips:
            point = clip['anchor']
            assert clip['team'] in (0,1)
            if clip['theme']=='前提':
                # The unit steps together. No single player owns this event.
                assert point['actor']==-1 and point['until']>clip['at']
            else:
                assert 0<=point['actor']<22, clip
        (root/'clips.json').write_text(json.dumps(clips,ensure_ascii=False,indent=2)+'\n')
        with (root/'selection.txt').open('w') as f:
            for item in clips:
                print(*(item[k] for k in ('id','key','at','start','end')),file=f)
        for key in ['before','after']:
            print(key,json.dumps({k:v for k,v in data[key].items() if k!='quality'},ensure_ascii=False))
        print('Selected',len(clips),'clips from',args.pairs*2,'games')
    else:
        data=json.loads((root/'summary.json').read_text())
        data['clips']=json.loads((root/'clips.json').read_text())
        for item in data['clips']:
            verified_clip(root/'frames',item)
        shell=Path(__file__).with_name('review.html').read_text()
        assert shell.count('__MATCH_DATA__')==1
        payload=json.dumps(data,ensure_ascii=False,separators=(',',':')).replace('<','\\u003c')
        (root/'index.html').write_text(shell.replace('__MATCH_DATA__',payload))
        print('wrote',root/'index.html','frames',sum(len(s['frames']) for s in data['clips']))

if __name__=='__main__':
    main()
