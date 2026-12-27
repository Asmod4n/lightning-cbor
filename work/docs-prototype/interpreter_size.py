# Splits the code of out/named.txt (llvm-nm --print-size --demangle) into interpreter, library and runtime.
import re, collections
names = {'program::': 'interpreter', 'interpreter::run': 'interpreter', 'interpreter::completions': 'interpreter'}
size, large = collections.Counter(), []
for line in open('out/named.txt'):
    m = re.match(r'\S+ (\S+) [tT] (.*)', line)
    if not m: continue
    n, f = int(m[1], 16), m[2]
    kind = 'interpreter' if re.search(r'^[^(]*interpreter::(program|run|completions)', f) or 'interpreter::program::' in f \
        else 'values and calls (table)' if 'interpreter::' in f else 'exports of the module' if f in ('run', 'complete', 'input', 'output', 'output_size') \
        else 'library' if 'cbor::' in f else 'runtime'
    size[kind] += n; large.append((n, kind, f[:100]))
print(dict(size), 'bytes of code, not compressed')
for x in sorted(large, reverse=True)[:14]: print(*x)
