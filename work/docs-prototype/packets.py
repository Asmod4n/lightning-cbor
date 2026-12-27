# usage: packets.py <directory of the site>   How many packets carry the first part of each page.
# A packet of TCP carries 1360 bytes on a phone, TLS takes 22 bytes of each record, and GitHub Pages sends about 700
# bytes of headers in front (counted on the page of the old documentation; HTTP/2 makes them smaller).
import gzip, math, pathlib, sys
packet, headers, record = 1360, 700, 22
for p in sorted(pathlib.Path(sys.argv[1]).glob('*.html')):
    text = p.read_bytes(); small = len(gzip.compress(text, 6)); extra = 0
    if b'href="style.css"' in text:
        extra = sum(len(gzip.compress((p.parent / f).read_bytes(), 6)) + headers for f in ('style.css', 'vscode.css') if (p.parent / f).exists())
    print(f'{p.name}: {small} bytes, {math.ceil((small + headers + record) / packet)} packets' + (f', and {extra} bytes of two style sheets' if extra else ''))
