"""Assemble the design document: numbering, cross references, TOC, cover."""
import re, html, subprocess, sys

import glob, json
src = ''.join(open(f, encoding='utf-8').read() for f in sorted(glob.glob('src*.html')))

num = {}          # id -> label text
kind = {}
ch, s2, s3, fign, tabn, app = 0, 0, 0, 0, 0, 0
toc = []
out = []

token_re = re.compile(r'(<h1[^>]*>.*?</h1>|<h2[^>]*>.*?</h2>|<h3[^>]*>.*?</h3>|<fig\s[^>]*>.*?</fig>|<tab\s[^>]*>.*?</tab>|<note>.*?</note>)', re.S)


def attrs(tag):
    return dict(re.findall(r'(\w+)="([^"]*)"', tag))


pos = 0
for m in token_re.finditer(src):
    out.append(src[pos:m.start()])
    pos = m.end()
    t = m.group(0)
    if t.startswith('<h1'):
        a = attrs(t[:t.index('>')])
        title = re.sub(r'<h1[^>]*>|</h1>', '', t)
        if 'front' in a.get('class', ''):
            out.append(f'<h1 id="{a["id"]}" class="{a.get("class", "")}">{title}</h1>')
            num[a['id']] = title
            continue
        if 'appendix' in a.get('class', ''):
            app += 1
            ch = 'A' if app == 1 else chr(64 + app)
            label = f'Appendix {ch}. {title}'
            num[a['id']] = f'Appendix {ch}'
        else:
            ch = (ch if isinstance(ch, int) else 0) + 1
            label = f'Chapter {ch}. {title}'
            num[a['id']] = f'Chapter {ch}'
        s2 = s3 = 0
        cls = a.get('class', '')
        out.append(f'<h1 id="{a["id"]}" class="{cls}">{label}</h1>')
        toc.append((1, a['id'], label))
    elif t.startswith('<h2'):
        a = attrs(t[:t.index('>')])
        title = re.sub(r'<h2[^>]*>|</h2>', '', t)
        s2 += 1; s3 = 0
        n = f'{ch}.{s2}'
        num[a['id']] = f'Section {n}'
        out.append(f'<h2 id="{a["id"]}">{n}. {title}</h2>')
        toc.append((2, a['id'], f'{n}. {title}'))
    elif t.startswith('<h3'):
        a = attrs(t[:t.index('>')])
        title = re.sub(r'<h3[^>]*>|</h3>', '', t)
        s3 += 1
        n = f'{ch}.{s2}.{s3}'
        num[a.get('id', n)] = f'Section {n}'
        out.append(f'<h3 id="{a.get("id", "s" + n)}">{n}. {title}</h3>')
    elif t.startswith('<fig'):
        head = t[:t.index('>')]
        a = attrs(head)
        cap = t[len(head) + 1:-len('</fig>')]
        fign += 1
        num[a['id']] = f'Figure {fign}'
        cls = a.get('class', '')
        style = f' style="width:{a["w"]}"' if 'w' in a else ''
        if not style and a['src'].endswith('.svg') and 'lcd' not in a.get('class', ''):
            m = re.search(r'viewBox="0 0 ([\d.]+) ([\d.]+)"', open(a['src']).read(2000))
            if m:
                pct = min(100.0, float(m.group(1)) / 7.6)
                style = f' style="width:{pct:.1f}%"'
        out.append(f'<div class="fig {cls}" id="{a["id"]}"><div class="cap">Figure {fign}. {cap}</div>'
                   f'<div class="fbody"><img src="{a["src"]}"{style}></div></div>')
    elif t.startswith('<tab'):
        head = t[:t.index('>')]
        a = attrs(head)
        body = t[len(head) + 1:-len('</tab>')]
        tabn += 1
        num[a['id']] = f'Table {tabn}'
        out.append(f'<div class="tab" id="{a["id"]}"><div class="cap">Table {tabn}. {a["cap"]}</div>{body}</div>')
    elif t.startswith('<note>'):
        body = t[6:-7]
        out.append(f'<div class="note"><div class="t">NOTE</div><div class="b">{body}</div></div>')
out.append(src[pos:])
doc = ''.join(out)


def ref(m):
    i = m.group(1)
    if i not in num:
        print('UNRESOLVED', i, file=sys.stderr)
        return f'??{i}'
    return f'<a href="#{i}">{num[i]}</a>'


doc = re.sub(r'\[\[([\w-]+)\]\]', ref, doc)

# TOC
t = ['<div class="toc">']
for lvl, i, label in toc:
    cl = 'l1' if lvl == 1 else 'l2'
    t.append(f'<div class="{cl}"><a href="#{i}">{label}</a><span class="d"></span><a class="p" href="#{i}"></a></div>')
t.append('</div>')
doc = doc.replace('<!--TOC-->', '\n'.join(t))

page = f'''<!DOCTYPE html><html lang="en"><head><meta charset="utf-8"><title>NanoMP3 Design and Architecture</title>
<link rel="stylesheet" href="style.css">
<script>window.PagedConfig = {{ auto: true, after: () => {{ window.__done = true; }} }};</script>
<script src="node_modules/pagedjs/dist/paged.polyfill.js"></script>
</head><body>{doc}</body></html>'''
open('doc.html', 'w', encoding='utf-8').write(page)
print('figures', fign, 'tables', tabn, 'chapters', ch)
