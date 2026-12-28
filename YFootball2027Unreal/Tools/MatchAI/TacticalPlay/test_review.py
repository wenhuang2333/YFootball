"""Exercise the self-contained tactical page in a browser with networking disabled."""
from argparse import ArgumentParser
from pathlib import Path

from playwright.sync_api import sync_playwright


def test(path):
    errors, requests = [], []
    with sync_playwright() as api:
        browser = api.chromium.launch(headless=True)
        try:
            page = browser.new_page(offline=True,viewport={"width":1420,"height":970},device_scale_factor=1)
            page.on("pageerror",lambda exc: errors.append(str(exc)))
            page.on("console",lambda m: errors.append(m.text) if m.type=="error" else None)
            page.on("request",lambda req: requests.append(req.url) if not req.url.startswith("file:") else None)
            page.set_default_timeout(8000)
            page.goto((path/'index.html').resolve().as_uri(),wait_until="networkidle")
            assert not errors,errors
            page.locator('#title').wait_for()
            buttons=page.locator('#clips button')
            count=buttons.count()
            assert count==len(page.locator('#clips button').all_text_contents()) and count>0
            assert page.locator('table').count()>=5
            assert page.locator('#field').is_visible()
            page.screenshot(path=path/'desktop.png')
            def current():
                return int(page.locator('#scrub').input_value())
            for j in range(count):
                b=buttons.nth(j)
                b.click()
                assert b.get_attribute("aria-pressed")=="true"
                assert page.locator("#title").inner_text() in b.inner_text()
                at=current()
                assert at>0
                theme=page.locator('#theme').inner_text()
                other=page.locator('#other')
                assert other.is_visible()==(theme in ('回看','越位','挑传'))
                if other.is_visible():
                    other.click()
                    assert (current()>at if theme=='挑传' else current()<at)
                    if theme=='回看':
                        assert page.locator('#sight').is_checked()
                        page.locator('#field').screenshot(path=path/'shoulder.png')
                    page.locator('#key').click()
                    assert current()==at
                page.locator('#prev').click()
                assert current()==at-1
                page.locator('#next').click()
                assert current()==at
                page.keyboard.press('ArrowLeft')
                assert current()==at-1
                page.locator('#key').click()
                assert current()==at
                page.locator('#scrub').press("Home")
                assert current()==0 and page.locator('#prev').is_disabled()
                page.locator('#scrub').press("End")
                assert page.locator('#next').is_disabled()
                page.locator('#key').click()
                assert current()==at
                assert not any(word in page.locator('main').inner_text() for word in ('undefined','NaN','Infinity'))
            if page.locator('#blind').is_visible():
                page.locator('#blind').click()
                assert page.locator('#score').is_hidden() and page.locator('#holder').is_hidden()
                assert page.locator('#theme').inner_text()=='随抽'
                page.locator('#blind').click()
                assert page.locator('#score').is_visible() and page.locator('#holder').is_visible()
            for name in ['paths','line','future','trail','sight','zoom']:
                control=page.locator('#'+name)
                before=control.is_checked()
                control.click()
                assert control.is_checked()!=before
                control.click()
            buttons.first.click()
            key=current()
            page.locator('#rate').select_option(".5")
            page.locator('#restart').click()
            page.wait_for_function('Number(document.querySelector("#scrub").value) > 2')
            page.locator('#play').click()
            assert 0<current()<key
            page.locator('#key').click()
            page.locator('h1').click()
            page.keyboard.press("Space")
            page.wait_for_function('n=>Number(document.querySelector("#scrub").value) > n',arg=key)
            page.keyboard.press("Space")
            assert current()>key
            page.locator('#key').click()
            page.locator("#rate").select_option("2")
            for name in ('results','checks','replay'):
                page.locator('a[href="#'+name+'"]').click()
                assert page.url.endswith('#'+name)
            page.evaluate("window.scrollTo({top:0,behavior:'instant'})")
            for w,h in [(1280,840),(1024,768),(820,1024),(390,844),(340,720)]:
                page.set_viewport_size(dict(width=w,height=h))
                page.wait_for_function("document.documentElement.scrollWidth<=window.innerWidth+1")
                assert page.locator('#field').bounding_box()['width']>w*.43
                if w==390:
                    page.locator('#replay').scroll_into_view_if_needed()
                    page.screenshot(path=path/'phone.png')
                    pitch=page.locator('#field')
                    full=pitch.screenshot()
                    page.locator('#zoom').check()
                    detail=pitch.screenshot(path=path/'detail.png')
                    assert full!=detail
                    page.locator('#zoom').uncheck()
                    assert full==pitch.screenshot()
            assert not errors and not requests, (errors,requests)
            print(f'{count} clips, offline loading, controls, keyboard, 6 viewport sizes passed')
        finally:
            browser.close()

if __name__=="__main__":
    arg=ArgumentParser()
    arg.add_argument('folder',type=Path)
    test(arg.parse_args().folder)
