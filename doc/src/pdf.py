import sys
from playwright.sync_api import sync_playwright
src, out = sys.argv[1], sys.argv[2]
with sync_playwright() as p:
    b = p.chromium.launch(executable_path="/usr/bin/google-chrome", args=["--allow-file-access-from-files"])
    pg = b.new_page()
    msgs=[]
    pg.on("console", lambda m: msgs.append(m.text))
    pg.on("pageerror", lambda e: msgs.append("PAGEERROR "+str(e)))
    pg.goto("file://"+src)
    pg.wait_for_function("window.__done === true", timeout=300000)
    n = pg.evaluate("document.querySelectorAll('.pagedjs_page').length")
    pg.pdf(path=out, prefer_css_page_size=True, print_background=True)
    print("pages", n)
    for m in msgs: print("LOG", m[:300])
    b.close()
