"""Read-only checks for playback and frame navigation. Requires local Python Playwright."""
import json
import sys
from pathlib import Path
from playwright.sync_api import sync_playwright

root = Path(sys.argv[1]).resolve()
assert (root/'index.html').is_file()
with sync_playwright() as playwright:
    browser=playwright.chromium.launch(headless=True)
    page=browser.new_page(viewport={'width':1360,'height':1024},device_scale_factor=1)
    errors=[]
    page.on('pageerror',lambda error:errors.append(str(error)))
    page.on('console',lambda m:errors.append(m.text) if m.type=='error' else None)
    page.on('request',lambda r:errors.append(r.url) if not r.url.startswith('file:') else None)
    page.goto((root/'index.html').as_uri(),wait_until='networkidle')
    assert not errors,errors
    assert page.locator('.player').count()==22
    tabs=page.locator('#tabs button')
    print('tabs',tabs.all_text_contents())
    print('open',page.locator('#clock').inner_text(),page.locator('#state').inner_text())
    suites=[kind for kind in ('regular','transitions') if (root/(kind+'.json')).exists()]
    for name in suites:
        menu=page.locator('#trDuration')
        if len(suites)>1:menu.select_option(name)
        assert menu.input_value()==name
        record=json.loads((root/(name+'.json')).read_text())
        if 'results' in record:
            assert '主胜 '+str(record['results']['homeWins'])+' 场' in page.locator('#outcomes').inner_text()
        assert page.locator('#transitionTest tbody tr').count()==4
        assert page.locator('#transitionTest tbody tr').nth(1).locator('td').last.inner_text()==format(record['totals']['turnovers'],',')
        assert page.locator('#transitionTest a').get_attribute('href')=='checks/'+name+'.csv'
    if len(suites)>1:
        menu.select_option(suites[0])
        page.evaluate("window.scrollTo(0,0)")
    if (root/'checks/matchup/matches.json').is_file():
        pairs=json.loads((root/'checks/matchup/matches.json').read_text())
        for surface in ('0','1','2','all'):
            page.locator('#surface').select_option(surface)
            record=pairs['formations'] if surface=='all' else pairs['surfaces'][surface]
            assert str(record['433']['n'])+' 场' in page.locator('#pairStats th').first.inner_text()
            assert page.locator('#pairStats tbody tr').nth(2).locator('td').last.inner_text()==format(record['532']['shots']/record['532']['n'],'.2f')
        page.evaluate("window.scrollTo(0,0)")
    if (root/'flow.json').exists():
        assert page.locator('#flowTest tbody tr').count()==6
    if (root/'outlets.json').exists():
        assert page.locator('#outletsTest tbody tr').count()==4
        d=json.loads((root/'outlets.json').read_text())['current']['totals']
        assert str(d['highSafetyCut'])+' / '+str(d['highSafety']) in page.locator('#outletsTest tbody tr').nth(1).inner_text()
    if (root/'forecast.json').exists():
        assert page.locator('#forecastTest tbody tr').count()==6
        expected=json.loads((root/'forecast.json').read_text())['air']['firstEdge']
        air_row=page.locator('#forecastTest tbody tr').nth(4).locator('td')
        assert air_row.nth(1).inner_text()==str(expected['called'])
        page.locator('#early').check()
        assert air_row.nth(1).inner_text()==str(expected['early']['n'])
        page.locator('#early').uncheck()
        page.evaluate("window.scrollTo(0,0)")
    page.set_viewport_size({'width':1360,'height':1146})
    page.screenshot(path=str(root/'overview.png'))
    page.set_viewport_size({'width':1360,'height':1024})
    page.screenshot(path=str(root/'desktop.png'),full_page=True)
    for tab in tabs.all():
        tab.click()
        assert tab.get_attribute('aria-pressed')=='true'
        assert page.locator('.player').count()<=22
        key=tab.get_attribute('data-key')
        assert all(page.evaluate('idx=>document.querySelector(idx?"#awayphase":"#homephase").textContent.includes(data.boards[idx])',i) for i in [0,1])
        if key=='old':
            assert not page.locator('#posLine').is_visible()
        else:
            if key=='final' or (key.startswith('v') and (root/'frames'/'profiles.txt').exists()):
                assert page.evaluate('data.profiles.length===22 && data.profiles.every(p=>p.length===24)')
                for idx in [0,2,5,9,11,17]:
                    page.evaluate('i=>{picked=i; update()}',idx)
                    assert page.locator('#profile').is_visible()
                    facts=page.locator('#profile .numbers b').all_text_contents()
                    assert len(facts)==6
                    if idx in [0,11]:
                        assert list(map(int,facts))==page.evaluate('i=>[18,19,20,21,0,3].map(j=>data.profiles[i][j])',idx)
                page.evaluate('()=>{picked=-1; update()}')
            ribbon=page.locator('#controlStrip')
            assert ribbon.is_visible()
            ribbon.click()
            value=page.locator('#seek')
            assert .48 < int(value.input_value())/int(value.get_attribute('max')) < .52
            extra=page.evaluate("frames.findIndex(f=>f[143]>0&&f[2]===1)")
            if extra>=0:
                page.evaluate("index=>seek(index)",extra)
                assert ' +' in page.locator('#clock').inner_text()
        if key in ('first','ue','standard','final'):
            assert page.locator('#shots img').count()>=7
            for img in page.locator('#shots img').all():
                assert ('final_game' in img.get_attribute('src'))==(key=='final')
                assert ('first_game' in img.get_attribute('src'))==(key=='first')
                assert ('standard_game' in img.get_attribute('src'))==(key=='standard')
                img.evaluate("img=>{img.loading='eager'}")
            page.evaluate("Promise.all(Array.from(document.images,i=>i.decode()))")
            assert page.evaluate("Array.from(document.images).every(i=>i.naturalWidth===1280)")
            # Screenshots stay aligned across halftime, stoppages and hold frames.
            pairs=json.loads((root/'episodes.json').read_text())[key]['photos']
            buttons=page.locator('#shots [data-photo]')
            assert buttons.count()==len(pairs)>0
            assert all(0<=p['renderGap']<=3 for p in pairs.values())
            assert page.locator('#photoTools').is_visible()
            test=buttons.nth(2)
            shot=test.get_attribute('data-photo')
            test.click()
            index=int(page.locator('#seek').input_value())
            assert index==pairs[shot]['sample']-1
            assert page.locator('#comparePhoto').inner_text()=='看实机截图'
            page.locator('#comparePhoto').click()
            assert page.locator('#photoLayer').is_visible() and not page.locator('#pitch').is_visible()
            img=page.locator('#photoLayer img')
            assert img.get_attribute('src').endswith('season/'+shot+'.png')
            assert img.evaluate("el=>el.decode().then(()=>el.naturalWidth===1280)")
            assert int(page.locator('#seek').input_value())==index
            page.locator('#photoLayer').click()
            assert not page.locator('#photoLayer').is_visible() and page.locator('#pitch').is_visible()
            assert int(page.locator('#seek').input_value())==index
            page.locator('#nextPhoto').click()
            assert int(page.locator('#seek').input_value())>index
            assert page.locator('#photoLayer').is_visible()
            page.locator('#fromPhoto').click()
            assert int(page.locator('#seek').input_value())==index
            assert not page.locator('#fromPhoto').is_visible()
            page.locator('#comparePhoto').click()
            page.locator('#prev').click()
            assert not page.locator('#photoLayer').is_visible()
        else:
            assert not page.locator('#photoTools').is_visible()
        for event in page.locator('#events button:enabled').all():
            event.click()
            loaded=page.locator('#seek').input_value()
            assert int(loaded)>0
            assert page.locator('#index').get_attribute('href')=='#'+key+'-'+str(int(loaded)+1)
            if event.inner_text() in ('五五开','空中争夺'):
                assert page.evaluate('bothCanReach(frames[n]) && frames[n][5]<0')
            if event.inner_text()=='护球告急':
                assert page.evaluate('frames[n][5]>=0 && !frames[n][120] && frames[n][117]===1-team(frames[n][5])')
                assert '已经占了先手' in page.locator('#desc').inner_text()
            if event.inner_text()=='防线间接应':
                assert '防线间接应' in page.locator('#player').inner_text()
        page.locator('#seek').press('End')
        assert page.locator('#clock').inner_text()=='90:00' and page.locator('#state').inner_text()=='全场结束'
        page.get_by_role('button',name='开球',exact=True).click()
        assert int(page.locator('#seek').input_value())==0
        page.locator('#next').click()
        assert page.locator('#seek').input_value()=='1'
        page.locator('#prev').click()
        page.locator('#play').click()
        page.wait_for_function("Number(document.getElementById('seek').value)>=2",timeout=5000)
        page.locator('#play').click()
        assert page.locator('#play').inner_text()=='播放'
    if (root/'first_game'/'season.begin').exists():
        # The board also accepts exact links into a historical record.
        page.goto((root/'index.html').as_uri()+'#ue-876')
        page.wait_for_function("document.getElementById('seek').value==='875'")
        assert page.locator('#tabs button[data-key="ue"]').get_attribute('aria-pressed')=='true'
        if page.locator('#clock').inner_text()=='57:52':
            assert page.locator('#state').inner_text()=='五五开'
            page.locator('#resolve').click()
            assert page.locator('#clock').inner_text()=='58:33'
            page.locator('#resolve').click()
        page.goto((root/'index.html').as_uri()+'#first-330')
        page.wait_for_function("document.getElementById('seek').value==='329'")
        assert page.locator('#tabs button[data-key="first"]').get_attribute('aria-pressed')=='true'
        for key in ('standard','final'):
            if not (root/(key+'_game')/'performance.json').exists():continue
            page.goto((root/'index.html').as_uri()+'#'+key+'-176')
            page.wait_for_function("key=>data.key===key && document.getElementById('seek').value==='175'",arg=key)
            assert page.locator('#tabs button[data-key="'+key+'"]').get_attribute('aria-pressed')=='true'
            assert ('10 分钟赛制' if key=='final' else '8 分钟赛制') in page.locator('#context').inner_text()
        print('passed exact links into the recorded matches')
    if (root/'final_game'/'highlights.json').is_file():
        page.locator('#tabs button[data-key="final"]').click()
        reels=page.locator('#reel')
        clips=page.evaluate('data.clips')
        assert reels.is_visible()==bool(clips)
        if clips:
            assert len(clips)+1==reels.locator('option').count()
            speed=page.locator('#speed')
            speed.select_option('2')
            for i,c in enumerate(clips):
                reels.select_option(str(c['start']))
                assert speed.input_value()=='.25'
                assert page.locator('#filmNotes').is_hidden()
                if i==0:
                    page.wait_for_function("!running",timeout=15000)
                else:
                    # Exercise the same playback clock deterministically.
                    page.evaluate("""() => {
                        for(let count=0;running&&count<150;count++){
                            cancelAnimationFrame(raf);tick(prior+200);
                        }
                    }""")
                assert not page.evaluate("running")
                assert int(page.locator('#seek').input_value())==c['end']-1
                assert page.locator('#caption').inner_text()==c['explanation']
                assert page.locator('#filmNotes').is_visible()
            page.evaluate('window.scrollTo(0,0)')
            page.screenshot(path=str(root/'checks'/'after-rebound.png'))
            for width in (1360,1024,912,820,430,390,360):
                page.set_viewport_size({'width':width,'height':930})
                assert page.evaluate('document.documentElement.scrollWidth <= innerWidth'),width
            page.set_viewport_size({'width':1360,'height':1024})
            page.locator('#again').click()
            assert page.evaluate('running') and page.locator('#filmNotes').is_hidden()
            page.locator('#next').click()
            assert not page.evaluate('running') and speed.input_value()=='2'
            assert reels.input_value()==''
            reels.select_option(str(clips[0]['start']))
            page.locator('#tabs button[data-key="ue"]').click()
            assert not page.evaluate('running') and reels.is_hidden() and speed.input_value()=='2'
            speed.select_option('1')
            print('passed',len(clips),'guided episodes with replay, cancellation and speed restore')
    # Use the balanced fixture for action-specific assertions. A genuine
    # independent game may contain no aerial duels.
    page.locator('#tabs button[data-key="v4"]').click()
    page.get_by_role('button',name='五五开',exact=True).click()
    before=int(page.locator('#seek').input_value())
    after=page.evaluate("n=>frames.findIndex((f,i)=>i>n&&(f[2]!==1||f[120]))",before)
    page.locator('#resolve').click()
    assert after>before and int(page.locator('#seek').input_value())==after
    page.locator('#resolve').click()
    assert int(page.locator('#seek').input_value())==before
    print('resolved contest at sample',before,'to',after,'and returned')
    page.locator('.player[data-id="2"]').click(force=True)
    assert '再点一次取消跟踪' in page.locator('#player').inner_text()
    page.locator('#runs').uncheck()
    assert page.locator('#traces polyline').count()==0
    page.locator('#runs').check()
    page.locator('#arrows').uncheck()
    assert page.locator('#link line').count()==0
    page.locator('#arrows').check()
    page.get_by_role('button',name='身体对抗',exact=True).click()
    assert page.locator('#state').inner_text()=='身体对抗'
    page.locator('#zoom').click()
    assert float(page.locator('#pitch').get_attribute('viewBox').split()[2]) < 35
    page.locator('#pitch').screenshot(path=str(root/'local.png'))
    page.locator('#zoom').click()
    assert page.locator('#pitch').get_attribute('viewBox')=='-56 -36.5 112 73'
    page.get_by_role('button',name='空中争夺',exact=True).click()
    assert page.locator('#state').inner_text()=='空中争夺'
    for width in (1280,1024,912,820,430,390,360):
        page.set_viewport_size({'width':width,'height':930})
        page.wait_for_timeout(90)
        assert page.evaluate("document.documentElement.scrollWidth <= innerWidth"),width
        if width==390:page.screenshot(path=str(root/'mobile.png'),full_page=True)
    if page.locator('#shots img').count():
        tabs.first.click()
        for width in (1360,1024,912,820,430,390,360):
            page.set_viewport_size({'width':width,'height':930})
            page.wait_for_timeout(80)
            assert page.evaluate("document.documentElement.scrollWidth <= innerWidth"),width
        page.locator('#shots').scroll_into_view_if_needed()
        page.evaluate("Promise.all(Array.from(document.images,i=>{i.loading='eager';return i.decode()}))")
        assert page.evaluate("Array.from(document.images).every(i=>i.naturalWidth===1280)")
    assert not errors,errors
    browser.close()
    print("passed navigation, playback, zoom, event search, offline resource isolation and seven widths")

