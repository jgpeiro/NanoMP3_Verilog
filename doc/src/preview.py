"""Render SVG files to PNG for a quick look: python3 preview.py fig/a.svg [fig/b.svg ...]"""
import sys, os
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(executable_path="/usr/bin/google-chrome")
    pg = b.new_page(device_scale_factor=1.6)
    for f in sys.argv[1:]:
        f = os.path.abspath(f)
        pg.goto('file://' + f)
        el = pg.query_selector('svg')
        out = '/tmp/prev_' + os.path.basename(f).replace('.svg', '.png')
        el.screenshot(path=out)
        print(out)
    b.close()
