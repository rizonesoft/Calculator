"""Look for what is Calculator's own on its built website, in Chromium.

    python3 tests/site_check.py <built site>

The SDK's audit looks at every page for itself. This knows which pages there have to be, where a search has to lead and
what Copy has to give. .github/workflows/site.yml runs it before anything is published.
"""
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import sys
import threading

from playwright.sync_api import sync_playwright

GUIDE = {'standard': 'Standard', 'keys': 'Keys', 'files': 'Files and settings', 'accessibility': 'Accessibility'}
SEARCHES = {'percent': 'docs/standard.html', 'screen reader': 'docs/accessibility.html', 'copy': 'docs/standard.html'}
REPOSITORY = 'https://github.com/rizonesoft/Calculator'
BUILD = ['git clone https://github.com/rizonesoft/ImpossibleSDK.git SDK', f'git clone {REPOSITORY}.git Calculator',
         'python SDK/tools/bootstrap.py', 'python SDK/tools/app_build.py Calculator']


class Quiet(SimpleHTTPRequestHandler):
    def log_message(self, *_):
        pass


def look(site):
    """What is not as it should be."""
    faults = []
    server = ThreadingHTTPServer(('127.0.0.1', 0), partial(Quiet, directory=str(site)))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    base = f'http://127.0.0.1:{server.server_port}/'
    try:
        with sync_playwright() as play:
            browser = play.chromium.launch()
            page = browser.new_context(permissions=['clipboard-read', 'clipboard-write']).new_page()
            errors = []
            page.on('pageerror', lambda err: errors.append(str(err)))
            page.set_default_timeout(10_000)

            def leads(address, wanted, heading):
                answer = page.goto(base + address)
                shown = page.inner_text('h1') if answer.ok and page.locator('h1').count() == 1 else None
                if shown is None or heading not in shown:
                    return faults.append(f'{address or "the home page"}: is not there, or is not "{heading}"')
                there = set(page.eval_on_selector_all('a[href]', 'all => all.map(a => a.href)'))
                faults.extend(f'{address or "the home page"}: does not lead to {one}'
                              for one in sorted(wanted) if one not in there)

            pages = {f'{base}docs/{name}.html' for name in GUIDE}
            leads('', {f'{base}docs/', REPOSITORY}, 'Calculator')  # the README there says what works
            leads('docs/', pages, 'Documentation')
            for name, heading in GUIDE.items():
                leads(f'docs/{name}.html', pages, heading)
            for words, wanted in SEARCHES.items():
                page.goto(f'{base}docs/')
                page.fill('#q', words)
                page.wait_for_selector('#results li')
                found = page.locator('#results li[data-url]')
                if not found.count():
                    faults.append(f'search for {words}: finds nothing')
                    continue
                found.first.click()
                page.wait_for_url(lambda url: '/docs/' in url and not url.endswith('/docs/'))
                if page.url.removeprefix(base).split('#')[0] != wanted:
                    faults.append(f'search for {words}: leads to {page.url.removeprefix(base)} and not to {wanted}')
            page.goto(f'{base}docs/')
            page.fill('#q', 'zebra')
            page.wait_for_selector('#results li')
            if page.locator('#results li[data-url]').count() or 'Nothing found' not in page.inner_text('#results'):
                faults.append('search for zebra: finds something')
            page.route('**/docs/search.json', lambda route: route.abort())
            page.goto(f'{base}docs/')
            page.fill('#q', 'percent')
            page.wait_for_selector('#results li')
            if (page.locator('#results li[data-url]').count()
                    or 'The search list could not be loaded' not in page.inner_text('#results')):
                faults.append('search with unavailable index: missing refusal message')
            page.unroute('**/docs/search.json')
            page.reload()
            page.fill('#q', 'percent')
            page.wait_for_selector('#results li')
            recovered = page.locator('#results li[data-url]')
            if not recovered.count():
                faults.append('search after index recovery: finds nothing')
            else:
                recovered.first.click()
                page.wait_for_url(lambda url: '/docs/' in url and not url.endswith('/docs/'))
                if page.url.removeprefix(base).split('#')[0] != SEARCHES['percent']:
                    faults.append(
                        f"search after index recovery: leads to {page.url.removeprefix(base)} and not to {SEARCHES['percent']}"
                    )
            page.goto(base)
            page.click('.copy')
            page.wait_for_function("document.querySelector('.copy').textContent == 'Copied'")
            copied = page.evaluate('navigator.clipboard.readText()').split('\n')
            if [line.strip() for line in copied if line.strip()] != BUILD:
                faults.append(f'Copy gives {copied}')
            page.wait_for_function("document.querySelector('.copy').textContent == 'Copy'")
            if errors:
                faults.append(f'uncaught page errors: {errors}')
            browser.close()
    finally:
        server.shutdown()
        server.server_close()
    return faults


if __name__ == '__main__':
    found = look(Path(sys.argv[1]).resolve(strict=True))
    print('\n'.join(found) or 'site: the guide, the search and the build command are as they should be')
    sys.exit(bool(found))
