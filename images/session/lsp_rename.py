import json, subprocess, sys, os, pathlib, urllib.parse

# usage: lsp_rename.py <root> <file> <line> <column> <new name> [<file> <line> <column> <new name>]...
# line and column count from 1. Starts clangd with a background index over compile_commands.json in <root>,
# waits for the index, asks for each rename and writes every edit. Prints each changed file and its edit count.
root = pathlib.Path(sys.argv[1]).resolve()
jobs = [sys.argv[i:i + 4] for i in range(2, len(sys.argv), 4)]

p = subprocess.Popen(["clangd-23", "--background-index", "--log=error", "-j=4",
                      f"--compile-commands-dir={root}"], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
next_id = 0


def send(method, params, notify=False):
    global next_id
    msg = {"jsonrpc": "2.0", "method": method, "params": params}
    if not notify:
        next_id += 1
        msg["id"] = next_id
    body = json.dumps(msg).encode()
    p.stdin.write(b"Content-Length: %d\r\n\r\n" % len(body) + body)
    p.stdin.flush()
    return msg.get("id")


def read():
    length = 0
    while True:
        line = p.stdout.readline()
        if not line:
            raise SystemExit("clangd ended")
        line = line.strip()
        if not line:
            break
        if line.lower().startswith(b"content-length:"):
            length = int(line.split(b":")[1])
    return json.loads(p.stdout.read(length))


def wait_for(i):
    while True:
        m = read()
        if m.get("method") == "window/workDoneProgress/create":
            send_response(m["id"])
        elif m.get("id") == i and "method" not in m:
            return m


def send_response(i):
    body = json.dumps({"jsonrpc": "2.0", "id": i, "result": None}).encode()
    p.stdin.write(b"Content-Length: %d\r\n\r\n" % len(body) + body)
    p.stdin.flush()


uri = lambda f: "file://" + urllib.parse.quote(str((root / f).resolve()))
wait_for(send("initialize", {"processId": os.getpid(), "rootUri": uri("."),
                             "capabilities": {"window": {"workDoneProgress": True},
                                              "workspace": {"workspaceEdit": {"documentChanges": True}}}}))
send("initialized", {}, notify=True)
for f, _, _, _ in jobs:
    send("textDocument/didOpen", {"textDocument": {"uri": uri(f), "languageId": "cpp", "version": 1,
                                                   "text": (root / f).read_text()}}, notify=True)
while True:
    m = read()
    if m.get("method") == "window/workDoneProgress/create":
        send_response(m["id"])
    if m.get("method") == "$/progress" and m["params"]["value"].get("kind") == "end" \
            and m["params"]["token"] == "backgroundIndexProgress":
        break
    if m.get("method") == "$/progress":
        v = m["params"]["value"]
        if v.get("message"):
            print("index", v.get("message"), file=sys.stderr, flush=True)

edits = {}
for f, line, col, name in jobs:
    r = wait_for(send("textDocument/rename", {"textDocument": {"uri": uri(f)},
                                              "position": {"line": int(line) - 1, "character": int(col) - 1},
                                              "newName": name}))
    if "error" in r:
        raise SystemExit(f"rename {f}:{line}:{col} -> {name}: {r['error']}")
    res = r["result"] or {}
    changes = res.get("changes") or {d["textDocument"]["uri"]: d["edits"] for d in res.get("documentChanges", [])}
    for u, es in changes.items():
        edits.setdefault(u, []).extend(es)
    # apply after each rename so that the next position stays valid only if it is in another symbol; positions of
    # later jobs must not be on lines that this rename changes
for u, es in edits.items():
    path = pathlib.Path(urllib.parse.unquote(u[len("file://"):]))
    lines = path.read_text().split("\n")
    for e in sorted(es, key=lambda e: (e["range"]["start"]["line"], e["range"]["start"]["character"]), reverse=True):
        s, t = e["range"]["start"], e["range"]["end"]
        assert s["line"] == t["line"]
        l = lines[s["line"]]
        lines[s["line"]] = l[:s["character"]] + e["newText"] + l[t["character"]:]
    path.write_text("\n".join(lines))
    print(len(es), path.relative_to(root) if path.is_relative_to(root) else path)
send("shutdown", None)
p.terminate()
