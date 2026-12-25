import collections,csv,sys
for name in sys.argv[1:]:
    groups=collections.defaultdict(list)
    for row in csv.DictReader(open(name)):
        row={k:float(v) for k,v in row.items()}
        key = int(row['variant']) if 'styles' in name or 'levels' in name or 'knobs' in name else 'all'
        if key!='all' and row['team']==1:continue
        groups[key].append(row)
    for key,rows in groups.items():
        def m(field):return sum(r[field] for r in rows)/len(rows)
        def ratio(field,base):return 100*m(field)/max(.0001,m(base))
        print(name.split('/')[-1],key,len(rows),'per team', 'pass %.1f %.1f%% max chain %.1f 3+ %.1f shots %.1f goals %.2f xg %.2f shotsDist %.1f lob %.1f cross %.1f back %.1f side %.1f carry %.1f skills %.1f high %.1f%% wide %.1f%% width %.1f crowd %.2f%% free %.1f%% still %.1f%% idleMax %.2fs foul %.1f off %.1f' % (m('passes'),ratio('complete','passes'),m('longest'),m('chains3'),m('shots'),m('goals'),m('xg'),ratio('shotDistance','footShots')/100,m('lob'),m('cross'),m('back'),m('side'),m('carry1s'),m('skills'),ratio('high','held'),ratio('wide','held'),ratio('widthSum','held')/100,ratio('crowd','held'),ratio('free','ticks'),ratio('idle','ticks'),max(r['maxIdle'] for r in rows)/60,m('fouls'),m('offsides')))
