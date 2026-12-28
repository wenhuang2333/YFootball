"""Verify one opt-in standalone run and the corresponding capture cues."""
from argparse import ArgumentParser
from collections import Counter
from pathlib import Path
import csv
import hashlib
import json
import math
import re
from PIL import Image, ImageStat

CUES=('禁区持球','双方各至少两人靠近','禁区出球','禁区攻门','门前碰撞或扑挡','双方接近无人球')
EVENT=re.compile(r'Box64 event (\d+) step (\d+) kind (\d+) actor (-?\d+) area (\d+) launch (\d+) spot ([\d.-]+) ([\d.-]+) id (\d+) penalty (\d+) att (\d+)')
PHOTO=re.compile(r'Box64 photo (Box64_(\d+)_(\d+)) step (\d+) minute ([\d.]+) ball ([\d.-]+) ([\d.-]+) ([\d.-]+) owner (-?\d+) near (\d+) (\d+)')
FIELDS='frame step kind actor area launch x y shot penalty att'.split()


def frame_costs(path,log,perf):
    # Match the frame suffix to UE's three-digit counter. The stadium probe
    # starts at CSV frame 100. Preserve the full set in the headline figures.
    captured={}
    anchor=0
    for line in log.splitlines():
        if 'LogTemp: Display: Fixture ' in line:
            anchor=int(line.split('Fixture ')[1].split()[0])
        if 'Tracing Screenshot "' not in line:continue
        hit=re.search(r'\[\s*(\d+)\]LogCore: Display: Tracing Screenshot "([^"]+)" taken with size: 1280 x 720',line)
        assert hit,line
        f=anchor+(int(hit[1])-100-anchor)%1000
        name=hit[2]
        if name!='TurfBoots':
            assert str(f)==re.search(r'\d+$',name)[0],name
        assert f not in captured and (path/'season'/(name+'.png')).is_file()
        captured[f]=name
    with (path/'fixture_frames.csv').open() as inp:
        rows=list(csv.DictReader(inp))
    assert len(rows)==perf['frames'] and all(int(row['Frame'])==i for i,row in enumerate(rows))
    nearby=set(i+1 for i in captured)
    # The pitch camera can request TurfBoots after the final whistle.
    tail=[(i,name) for i,name in captured.items() if i>=len(rows)]
    assert all(name=='TurfBoots' for i,name in tail)
    assert all(i>=0 for i in captured)
    def sample(indices):
        times=sorted(float(rows[i]['FrameTime']) for i in indices)
        if not times:return {'count':0}
        return dict(count=len(times),p50=times[math.ceil(.50*len(times))-1],p95=times[math.ceil(.95*len(times))-1],
                    over100=sum(t>100 for t in times),worst=times[-1])
    def group(i):return 'capture' if i in captured else 'following' if i in nearby else 'other'
    stats={k:sample(i for i in range(len(rows)) if group(i)==k) for k in ('capture','following','other')}
    stats['all']=sample(range(len(rows)))
    stats['after_full_time']=tail
    assert abs(stats['all']['p95']-perf['FrameTime']['p95'])<.002
    with (path/'frame-audit.csv').open('w',encoding='utf8',newline='') as out:
        w=csv.writer(out)
        w.writerow(['frame','group','capture','previousCapture','ms'])
        w.writerows([i,group(i),captured.get(i,''),captured.get(i-1,''),r['FrameTime']] for i,r in enumerate(rows))
    return stats


def verify(path):
    perf=json.loads((path/'performance.json').read_text())
    assert perf['minutes']==90 and perf['players']==22 and not perf['fixed_step']
    log=(path/'season.log').read_text(errors='replace')
    for s in ['-StadiumSeason','-CaptureBox64','-YFUseStarterDB','YFAI44 duration 10',
              "Game class is 'FootballGameMode'","Bringing World /Game/Maps/L_MainStadium"]:
        assert s in log,s
    for s in ('Using default material instead','was not found in shader map','Marking Job Queue overflow',
              'Ensure condition failed','Fatal error:','Assertion failed:','Failed to compile Material'):
        assert s.lower() not in log.lower(),s
    for file in ('module.audit','maps.audit','build.audit'):
        lines=(path/file).read_text().splitlines()
        assert lines and all(row.endswith(' OK') for row in lines), file
    setup=re.findall(r'YFAI44 setup ([\d -]+)',log)
    assert len(setup)==1 and setup[0].split()[0]=='2027' and setup[0].split()[3]=='0'
    roster=re.findall(r'YFAI44 player (.+)',log)
    assert len(roster)==22 and [int(row.split()[0]) for row in roster]==list(range(22))
    profiles=re.findall(r'YFAI44 attributes (\d+) (\[[0-9,\-]+\])',log)
    assert [int(i) for i,_ in profiles]==list(range(22))
    assert all(len(json.loads(row))==24 for i,row in profiles)
    context=re.findall(r'YFContext match=(.+)',log)
    assert len(context)==1 and context[0].startswith('1 coach=1')
    assert 'ProbeServer skipped' in log
    # These are samples from the independent live observer, not the Box64 stream.
    tape=[json.loads(row) for row in re.findall(r'YFAI44 frame (\[[0-9,\-]+\])',log)]
    assert len(tape)>=5250 and tape[0][0]==0 and tape[-1][:3]==[9000,2,5]
    assert perf['score']=='-'.join(map(str,tape[-1][3:5]))
    assert all(a[0]<=b[0] and a[129]<=b[129] for a,b in zip(tape,tape[1:]))
    assert all(len(row)==144 and not (row[119] and row[120]) and
               (not row[120] or row[5]>=0 and row[117]==row[5]//11) for row in tape)
    assert all(row[i]<0 or row[i]!=row[i+2] for row in tape for i in (121,122))
    readings=dict(samples=len(tape),turnovers=tape[-1][129],shots=[tape[-1][12],tape[-1][15]],
                  extra=[max(row[143] for row in tape if row[1]==half) for half in (1,2)])
    events=[dict(zip(FIELDS,row)) for row in EVENT.findall(log)]
    assert events and all(int(x['step'])<=int(y['step']) for x,y in zip(events,events[1:]))
    with (path/'box-events.csv').open('w',encoding='utf8',newline='') as file:
        w=csv.DictWriter(file,fieldnames=FIELDS)
        w.writeheader()
        w.writerows(events)
    launches=[int(e['shot']) for e in events if e['launch']=='1']
    assert launches==sorted(set(launches)) and all(i>0 for i in launches)
    # An annulled attempt or own goal may change the scorer's total. Keep both.
    tallies=Counter(launches=len(launches),official=sum(readings['shots']))
    for e in events:
        x,y=abs(float(e['x'])),abs(float(e['y']))
        area=e['area']=='1'
        if min(abs(x-36),abs(x-52.5),abs(y-20.16))>.001:
            assert area==(36<=x<=52.5 and y<=20.16)
        if e['launch']=='1' and e['penalty']=='0':
            tallies['nonPenalty']+=1
            tallies['inArea']+=area
            if int(e['kind']) in (3,4):
                tallies['foot']+=1
                tallies['inFoot']+=area
            if int(e['kind'])==5:
                tallies['head']+=1
        if area:
            if e['kind']=='1' and int(e['actor'])//11==int(e['att']):
                tallies['passes']+=1
            if int(e['kind']) in (12,13,14,16,17,19,20):
                tallies['impacts']+=1
    shots=[]
    hashes=set()
    for name,cue,frame,step,minute,x,y,z,actor,home,away in PHOTO.findall(log):
        file=path/'season'/(name+'.png')
        assert 'Tracing Screenshot "'+name+'"' in log,name
        with Image.open(file) as im:
            assert im.size==(1280,720) and max(ImageStat.Stat(im.convert('RGB')).stddev)>9,file
        digest=hashlib.sha256(file.read_bytes()).hexdigest()
        assert digest not in hashes,name
        hashes.add(digest)
        shots.append(dict(file=file.name,sha256=digest,cue=int(cue),frame=int(frame),step=int(step),
                          time=float(minute),x=float(x),y=float(y),z=float(z),
                          home=int(home),away=int(away),owner=int(actor)))
    assert shots and len(shots)==len(list((path/'season').glob('Box64_*.png')))
    for s in shots:
        same=[e for e in events if int(e['frame'])==s['frame']]
        cue=s['cue']
        if cue==0: assert s['owner']>=0
        if cue==1: assert s['owner']>=0 and min(s['home'],s['away'])>=2
        if cue==5: assert s['owner']<0 and min(s['home'],s['away'])>0
        if cue not in (2,3,4):continue
        matching=[e for e in same if e['area']=='1' and
                  (cue==2 and e['kind']=='1' or cue==3 and e['launch']=='1' or
                   cue==4 and int(e['kind']) in (12,13,16,17,19,20))]
        assert matching,s['file']
        e=matching[-1]
        assert 0<=s['step']-int(e['step'])<=6
        s['event']=e
    timings=frame_costs(path,log,perf)
    info=dict(setup=setup[0],players=roster,attributes=profiles,context=context[0],timings=timings,
              readings=readings,totals=tallies,photos=shots,performance=perf)
    (path/'box-game.json').write_text(json.dumps(info,ensure_ascii=False,indent=2))
    print(path,len(shots),'photos',perf['score'],dict(tallies),perf['FrameTime'])
    return info


if __name__=='__main__':
    parser=ArgumentParser()
    parser.add_argument('report',type=Path)
    verify(parser.parse_args().report)
