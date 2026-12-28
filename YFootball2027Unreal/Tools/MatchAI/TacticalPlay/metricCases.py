"""Audit unit, boundary and attribution checks. No simulated fixtures are replaced."""
from areaReview import *
from collections import Counter,defaultdict
def ev(kind,step,p=9,sid=0,shot=0,x=41,y=0,team=0,phase=1):
    return Counter(key=2,step=step,half=1,phase=phase,kind=kind,actor=p,att=team,x=x,y=y,z=.11,
                   shot=shot,id=sid,nearA=2,nearD=2,attackers=3,defenders=4,gx=51,gap=1.1)
def sample(*events):
    teams=[Counter(key=2,duration=2000,shots=sum(bool(e['shot']) for e in events)),Counter(key=2)]
    return count_game(teams,list(events),defaultdict(list))

assert box(ev(3,0,x=36,y=20.16))
assert not box(ev(3,0,x=35.999,y=16))
assert not box(ev(3,0,x=52,y=-20.161))
assert not box(ev(3,0,x=52.501))
start=ev(3,10,sid=1,shot=1,x=31)
rebound=ev(17,35,p=11,sid=1,x=50)
end=ev(3,45,p=7,sid=2,shot=1,x=47)
c=sample(start,rebound,end)
assert (c['inFoot'],c['foot'],c['inDuel'],c['secondShot'],c['savedShot'])==(1,2,1,1,1)
c=sample(start,ev(BLOCK,30,p=16,sid=1),rebound,end)
assert c['secondShot']==1 and c['inBlocked']==0 and c['deflect']==2
for k in (PASS,CLEAR,HEADER,TOUCH,SECURE,22,23,24,26):
    c=sample(start,rebound,ev(k,37,p=16),end)
    assert c['secondShot']==0,(k,c)
assert sample(start,rebound,ev(SECURE,36,p=8),end)['secondShot']==1
assert not sample(start,rebound,ev(3,276,p=7,sid=2,shot=1))['secondShot']
assert sample(start,rebound,ev(3,275,p=7,sid=2,shot=1))['secondShot']==1
assert not sample(start,rebound,ev(3,39,p=7,sid=2,shot=1,phase=2))['secondShot']
assert sample(ev(BLOCK,38,p=18),end)['otherRepeat']==1
assert not sample(ev(BLOCK,38,p=18),end)['secondShot']
deliver=ev(PASS,2,p=8,x=47,y=-13)
trap=ev(TRAP,35,p=7,x=43,y=-4)
c=sample(deliver,trap,end)
assert (c['insideHit'],c['cutHit'],c['squareHit'],c['quick'],c['insideShot'])==(1,1,0,1,1)
c=sample(deliver,ev(BLOCK,10,p=19),trap,end)
assert c['insidePass']==c['cutOut']==1 and c['insideShot']==c['insideHit']==0
assert sample(deliver,trap,ev(PASS,39,p=7),end)['insideShot']==0
assert sample(ev(PASS,6,p=8,x=31),trap,end)['entryShot']==1
assert not sample(deliver,trap,ev(3,37,p=8,sid=1,shot=1))['insideShot']
assert sample(ev(5,16,p=9,sid=1,shot=2),ev(3,22,p=10,sid=2,shot=4))['foot']==0
assert sample(ev(8,5,p=9,sid=1,shot=3),ev(9,11,p=10,sid=2,shot=4))['open']==0
assert sample(ev(TOUCH,1),ev(SECURE,45,p=9))['headSelf']==1
assert sample(ev(TOUCH,1),ev(SECURE,45,p=19),ev(SECURE,73,p=9))['headKeep']==0
gk=ev(PASS,1,p=11)
c=sample(gk,ev(SECURE,11,p=17),ev(SECURE,24,p=9),ev(3,26,p=9,sid=1,shot=1,x=31),rebound,end)
assert c['gkDanger']==1 and c['gkLoss']==1 and c['gkShot']==c['gkAfter']==2
assert c['scrapDefend']+c['scrapAttack']==c['scrap']
save=ev(17,10,p=11)
attack=ev(10,25,p=8)
defend=ev(10,25,p=13)
assert sample(save,attack)['scrapAttack']==1
assert sample(save,defend)['scrapDefend']==1
assert sample(save,ev(3,160,p=9,sid=2,shot=1))['scrapShot']==1
assert not sample(save,ev(3,161,p=9,sid=2,shot=1))['scrap']
assert sample(save,attack,ev(12,40,p=14),ev(10,45,p=9))['scrap']==1
assert sample(save,attack,ev(12,161,p=14),ev(10,165,p=9))['scrap']==2
for s in (ev(10,19,p=11),ev(10,10,p=7),ev(10,20,p=7,x=35.9),ev(10,20,p=7,phase=2),
          ev(10,20,p=7,team=1),ev(23,11,p=11),ev(SECURE,12,p=7),ev(CLAIM,11,p=7)):
    assert not sample(save,s,attack)['scrap']
for side in ('nearA','nearD'):
    empty=save.copy()
    empty[side]=0
    assert not sample(empty,attack)['scrap']
assert sample(ev(3,20,sid=1,shot=1,x=42.5,y=-5.5))['frontFoot']==1
assert sample(ev(5,20,sid=1,shot=2,x=42.5,y=5.5))['frontHead']==1
assert not sample(ev(3,20,sid=1,shot=1,x=42.4999,y=-5.5))['frontFoot']
assert not sample(ev(3,20,sid=1,shot=1,x=42.5,y=-5.501))['frontFoot']
finish=ev(3,45,p=8,sid=2,shot=1,x=47)
assert sample(save,attack,finish)['arriveShot']==1
assert sample(save,attack,ev(3,101,p=8,sid=2,shot=1))['arriveShot']==0
assert sample(save,attack,ev(CLAIM,29,p=13),finish)['arriveShot']==0
assert sample(save,attack,ev(3,73,p=9,sid=2,shot=1))['arriveShot']==0
assert sample(empty,attack,end)['arrived']==1 and not sample(empty,attack,end)['scrap']
far=attack.copy()
far['nearD']=0
assert not sample(save,far)['arrived'] and sample(save,far)['scrap']==1
print("PASS contested second balls, possession changes, duplicates and central finishes.")
print("PASS boundaries, launches, pass interception, follow-ups, keeper turnover, repeated impacts and interrupted play.")
