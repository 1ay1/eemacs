#!/usr/bin/env python3
"""A language server that has something to say at every key: an error on each
"bad" in the file, and a hint ("arg:") after each "f(" ."""
import json
import re
import sys

text = ""


def send(body):
    data = json.dumps({"jsonrpc": "2.0", **body}).encode()
    sys.stdout.buffer.write(b"Content-Length: %d\r\n\r\n" % len(data) + data)
    sys.stdout.buffer.flush()


def places(pattern):
    for n, line in enumerate(text.split("\n")):
        for m in re.finditer(pattern, line):
            yield n, m.start(), m.end()


def publish(uri, version):
    send({"method": "textDocument/publishDiagnostics", "params": {
        "uri": uri, "version": version,
        "diagnostics": [{"range": {"start": {"line": n, "character": a}, "end": {"line": n, "character": b}},
                         "severity": 1, "message": "a bad word"} for n, a, b in places("bad")]}})


while True:
    length = 0
    while True:
        header = sys.stdin.buffer.readline()
        if not header:
            sys.exit(0)
        header = header.strip()
        if not header:
            break
        if header.lower().startswith(b"content-length:"):
            length = int(header.split(b":")[1])
    msg = json.loads(sys.stdin.buffer.read(length))
    method = msg.get("method")
    if method == "exit":
        sys.exit(0)
    if method in ("textDocument/didOpen", "textDocument/didChange"):
        doc = msg["params"]["textDocument"]
        text = doc["text"] if method.endswith("didOpen") else msg["params"]["contentChanges"][-1]["text"]
        publish(doc["uri"], doc.get("version", 0))
    if "id" not in msg or method is None:
        continue
    result = None
    if method == "initialize":
        result = {"capabilities": {"textDocumentSync": 1, "inlayHintProvider": True}}
    elif method == "textDocument/inlayHint":
        span = msg["params"]["range"]
        result = [{"position": {"line": n, "character": b}, "label": "arg:", "kind": 2, "paddingRight": True}
                  for n, a, b in places(r"\bf\(") if span["start"]["line"] <= n <= span["end"]["line"]]
    send({"id": msg["id"], "result": result})
