#!/usr/bin/env python3
"""A language server that knows one thing: what a renamed file's importers say then."""
import json, os, re, sys
from urllib.parse import unquote, urlparse

root = None


def read():
    n = 0
    while (line := sys.stdin.buffer.readline().strip()):
        if line.lower().startswith(b"content-length:"):
            n = int(line.split(b":")[1])
    return json.loads(sys.stdin.buffer.read(n)) if n else None


def send(**m):
    b = json.dumps({"jsonrpc": "2.0", **m}).encode()
    sys.stdout.buffer.write(b"Content-Length: %d\r\n\r\n" % len(b) + b)
    sys.stdout.buffer.flush()


def stem(uri):
    return os.path.splitext(os.path.basename(unquote(urlparse(uri).path)))[0]


def edits(old, new):
    out = []
    for name in sorted(os.listdir(root)):
        if name.startswith(".") or not name.endswith(".zimp"):
            continue
        path = os.path.join(root, name)
        with open(path) as f:
            lines = f.read().split("\n")
        found = [(i, m) for i, l in enumerate(lines) for m in re.finditer(r"(?<=import )" + stem(old) + r"$", l)]
        if found:
            out.append({"textDocument": {"uri": "file://" + path, "version": None},
                        "edits": [{"range": {"start": {"line": i, "character": m.start()}, "end": {"line": i, "character": m.end()}},
                                   "newText": stem(new)} for i, m in found]})
        else:   # (as basedpyright does)
            out.append({"textDocument": {"uri": "file://" + path, "version": None}, "edits": []})
    return {"documentChanges": out}


while (m := read()) is not None:
    what = m.get("method")
    if what == "initialize":
        root = m["params"]["rootPath"]
        only = {"filters": [{"pattern": {"glob": "**/*.{zimp,zi}", "matches": "file"}}]}
        send(id=m["id"], result={"capabilities": {"textDocumentSync": 1, "workspace": {"fileOperations": {"willRename": only, "didRename": only}}}})
    elif what == "workspace/willRenameFiles":
        f = m["params"]["files"][0]
        if stem(f["newUri"]) == "broken":
            send(id=m["id"], error={"code": -32603, "message": "no idea"})
        else:
            send(id=m["id"], result=edits(f["oldUri"], f["newUri"]))
    elif what == "workspace/didRenameFiles":
        with open(os.path.join(root, "told"), "w") as f:
            f.write(stem(m["params"]["files"][0]["newUri"]))
    elif what == "exit":
        break
    elif "id" in m and what:
        send(id=m["id"], result=None)
