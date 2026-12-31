# usage: read_comments.py <AST as JSON> <header with the comments>
# Writes the functions as C++ initializers of `function` in src/write_pages.cpp.
import json, re, sys
source = open(sys.argv[2], 'rb').read()
text = open(sys.argv[1]).read()
decoder, i, roots = json.JSONDecoder(), 0, []
while (i := text.find('{', i)) >= 0:
    node, i = decoder.raw_decode(text, i)
    roots.append(node)

# The order in which the C++ standard describes a function ([structure.specifications], paragraph 3).
ORDER = ['Constraints', 'Mandates', 'Preconditions', 'Effects', 'Synchronization', 'Postconditions', 'Returns', 'Throws',
         'Complexity', 'Remarks']
HEADERS = {'doc_end': 'cbor/doc_end.hpp', 'diagnose': 'cbor/edn.hpp', 'structs.at_path': 'cbor/path.hpp',
           'from_chars': 'cbor/chrono.hpp'}
# The functions that read a text and no CBOR.
OF_A_TEXT = {'from_chars'}

def literal(s): return 'R"~(' + s + ')~"'
def flag(b): return 'true' if b else 'false'
def listed(items): return '{' + ', '.join(items) + '}'
def words(node):
    if node.get('kind') == 'TextComment': return [node['text'].strip()]
    return [w for c in node.get('inner', []) for w in words(c)]
def said(node): return ' '.join(w for w in words(node) if w)

def pieces(sentence, arguments):
    parts = re.split(r'`([^`]*)`', sentence)
    return listed('{%s, %s, %s}' % (flag(k % 2), flag(k % 2 and p in arguments), literal(p))
                  for k, p in enumerate(parts) if p)

def declared_as(function):
    b, e = function['range']['begin'], function['range']['end']
    return re.sub(r'\s+', ' ', source[b['offset']:e['offset'] + e['tokLen']].decode()).removeprefix('constexpr ') + ';'

def one(function, scope, overloads):
    comment = next(c for c in function['inner'] if c['kind'] == 'FullComment')['inner']
    params = [c for c in comment if c['kind'] == 'ParamCommandComment']
    arguments = {p['param'] for p in params}
    of_the_template = [c for c in comment if c['kind'] == 'TParamCommandComment']
    declared = '\n'.join(declared_as(f) for f in [function, *overloads])
    name = (scope + function['name']).removeprefix('cbor::').replace('::', '.')
    declaration = [(p, p in arguments) for p in re.split(r'(\b(?:%s)\b)' % '|'.join(sorted(arguments)), declared) if p]
    elements, errors, throws = {}, [], []
    for c in comment:
        if c['kind'] != 'BlockCommandComment': continue
        command, content = c['name'], said(c)
        if command == 'par':
            title = c['args'][0]
            assert title in ORDER, title
            elements[title] = content
        elif command == 'returns': elements['Returns'] = content
        elif command in ('retval', 'throws'):
            (errors if command == 'retval' else throws).append((c['args'][0], content))
        else: raise SystemExit('the command ' + command + ' is not known')
    summary = next(said(c) for c in comment if c['kind'] == 'ParagraphComment' and said(c))
    rfcs = sorted(set(re.findall(r'RFC \d+', ' '.join(elements.values()))) | ({'RFC 8949'} - ({'RFC 8949'} if name in OF_A_TEXT else set())))
    cell = lambda pair: '{%s, %s}' % (literal(pair[0]), pieces(pair[1], arguments))
    in_order = [(t, elements[t]) for t in ORDER if t in elements]
    assert [e for e, _ in errors] == sorted(e for e, _ in errors), 'the errors stand in alphabetical order'
    header = HEADERS.get(name, 'cbor/' + name.split('.')[0] + '.hpp')
    open(f'out/{name}.declaration', 'w').write(f'#include <{header}>\n\n{declared}')
    return '{' + ',\n '.join([
        literal(name), literal(scope + function['name']), literal(header),
        listed('{%s, %s}' % (literal(p), flag(a)) for p, a in declaration), literal(summary),
        listed('{%s, %s, %s, %s}' % (literal(p['param']), flag(p.get('direction') == 'out'), flag('direction' not in p), pieces(said(p), arguments))
               for p in of_the_template + params),
        listed(cell(x) for x in in_order if ORDER.index(x[0]) < ORDER.index('Returns')),
        listed([pieces(elements['Returns'], arguments)]),
        listed(cell(x) for x in throws),
        listed(cell(x) for x in in_order if ORDER.index(x[0]) > ORDER.index('Throws')),
        listed(cell(x) for x in errors), literal(', '.join(rfcs)), 'std::nullopt']) + '}'

found = {}
def walk(node, scope):
    if node.get('kind') == 'NamespaceDecl': scope += node.get('name', '') + '::'
    if node.get('kind') == 'FunctionDecl':
        comment = [c for f in node.get('inner', []) if f['kind'] == 'FullComment' for c in f['inner']]
        if any(c['kind'] == 'ParamCommandComment' for c in comment):
            found.setdefault(node['id'], (node, scope, []))
        # An overload stands behind the function that has the description.
        elif any(c['kind'] == 'VerbatimLineComment' for c in comment):
            described = [f for f in found.values() if f[1] + f[0]['name'] == scope + node['name']][-1]
            if node['id'] not in [o['id'] for o in described[2]]: described[2].append(node)
        return
    for c in node.get('inner', []): walk(c, scope)
for r in roots: walk(r, '')
print(',\n'.join(one(*f) for f in found.values()))
