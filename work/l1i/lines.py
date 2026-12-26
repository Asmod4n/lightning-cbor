# Reads the dumps of callgrind and prints for each row the 64-byte lines of code that ran, in KiB, for each object.
import collections
import glob
import re
import sys

LINES_PER_KIB = 16
top = '--functions' in sys.argv
for block in sys.argv[1].split(','):
    for cc in ('gxx', 'clang'):
        paths = [p for p in glob.glob(f'/l/out/{block}.{cc}.cg.*') if p.rsplit('.', 1)[1].isdigit()]
        for path in sorted(paths, key=lambda p: int(p.rsplit('.', 1)[1])):
            name, ob, fn, skip = None, '', '', False
            lines, by = collections.defaultdict(set), collections.defaultdict(set)
            for line in open(path):
                line = line.rstrip('\n')
                if line.startswith('desc: Trigger:'):
                    found = re.search(r'Client Request: (.*)', line)
                    name = found and found.group(1)
                elif line.startswith('ob='):
                    ob = line[3:]
                elif line.startswith('fn='):
                    fn = line[3:]
                elif line.startswith('calls='):
                    skip = True
                elif line.startswith('0x'):
                    if skip:
                        skip = False
                        continue
                    if fn.startswith('foreign_') or 'State::iterator' in fn:
                        continue
                    where = int(line.split()[0], 16) >> 6
                    lines['binary' if '/bin/' in ob else 'system'].add(where)
                    by[fn].add(where)
            if name:
                a, b = len(lines['binary']) / LINES_PER_KIB, len(lines['system']) / LINES_PER_KIB
                print(f'{block:18} {cc:5} {name:44} binary {a:6.2f} system {b:5.2f} sum {a + b:6.2f} KiB')
                if top:
                    for f, s in sorted(by.items(), key=lambda x: -len(x[1]))[:6]:
                        print(f'      {len(s) / LINES_PER_KIB:6.2f} {f[:150]}')
