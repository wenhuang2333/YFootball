"""Exercise the offline replay from local disk, then leave full-size UI samples."""
import json
from pathlib import Path
import sys
from playwright.sync_api import sync_playwright


def check(root):
    data=json.loads((root/'review.json').read_text())
    errors=[]
    with sync_playwright() as api:
        browser=api.chromium.launch(headless=True)
        try:
            page=browser.new_page(offline=True,viewport={'width':1440,'height':1060},device_scale_factor=1)
            page.on('pageerror',lambda e:errors.append(str(e)))
            page.on('request',lambda r:errors.append(r.url) if not r.url.startswith('file:') else None)
            page.set_default_timeout(8000)
            page.goto((root/'index.html').resolve().as_uri())
            assert page.locator('#pick option').count()==len(data['clips'])
            assert page.locator('#rows tr').count()==len(data['metrics'])
            for n,c in enumerate(data['clips']):
                page.select_option('#pick',str(n))
                assert page.inner_text('#title')==c['title']
                assert page.locator('#cone').is_checked()==c['title'].startswith('小角度')
                page.click('#jump')
                assert page.input_value('#timeline')==str(c['at']-c['earliest'])
                assert page.locator('#list button').count()>0
                assert page.inner_text('#elapsed')=='0.00 秒'
                if n==0 or c['title']=='二点补射' and c['sample']=='代表片段':
                    page.screenshot(path=str(root/('desktop.png' if n==0 else 'second.png')))
                page.locator('#list button').first.click()
            for option in ('all','head','goal','foot'):
                page.select_option('#filter',option)
                for i,points in enumerate(data['maps']):
                    rows=[p for p in points if option=='all' or option=='head' and p[2]==2 or option=='foot' and p[2]==1 or option=='goal' and p[3]]
                    assert page.inner_text(f'#n{i}').startswith(f"{sum(p[4] for p in rows)} / {len(rows)} ")
                    assert sum(map(int,page.locator(f'#d{i} b').all_text_contents()))==len(rows)
            page.locator('#shootmap').screenshot(path=str(root/'locations.png'))
            page.click('#back')
            page.click('#forward')
            page.click('#next')
            assert page.input_value('#pick')=='0'
            for k in ('wide','orders','paths','race','cone','counts'):
                page.locator('#'+k).click()
            page.click('#jump')
            page.select_option('#speed','1')
            page.click('#play')
            page.wait_for_function("Number(document.getElementById('timeline').value)>10")
            page.click('#play')
            assert page.inner_text('#play')=='播放'
            page.click('#wide')
            page.click('#jump')
            page.set_viewport_size({'width':390,'height':844})
            page.evaluate('scrollTo(0,0)')
            assert page.evaluate('document.documentElement.scrollWidth<=innerWidth')
            page.screenshot(path=str(root/'compact.png'))
            refs=[c['ref'] for c in data['clips']]
            assert len(set(refs))==len(refs)
            for n in (len(refs)-1,0):
                page.goto((root/'index.html').resolve().as_uri()+'#'+refs[n])
                page.wait_for_function("i=>document.getElementById('pick').value===String(i)",arg=n)
                assert page.inner_text('#title')==data['clips'][n]['title']
                assert page.inner_text('#elapsed')=='0.00 秒'
            assert not errors,errors
        finally:
            browser.close()
    print('offline UI passed',len(data['clips']),'clips',len(data['metrics']),'metrics')


if __name__=='__main__':
    check(Path(sys.argv[1]))
