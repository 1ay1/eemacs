#!/usr/bin/env python3
"""A language server that completes: argv[1] seconds before every list.

It knows a few names.  A word of one or two letters gets the first two that
match and "there are more" (isIncomplete); a longer one gets them all.  A
function comes as a snippet when the client says it can take one, and its
documentation only when asked (completionItem/resolve)."""
import json
import sys
import time

delay = float(sys.argv[1])
NAMES = [("print_line", 3, "print_line(${1:text}, ${2:count})$0", "void"),
         ("print_all", 3, "print_all($0)", "void"),
         ("printer", 6, None, "struct printer"),
         ("private_key", 6, None, "int"),
         ("pair", 3, "pair(${1:a}, ${1:a})", "void")]
text = ""
snippets = False
asked = 0


def send(body):
    data = json.dumps(body).encode()
    sys.stdout.buffer.write(b"Content-Length: %d\r\n\r\n" % len(data) + data)
    sys.stdout.buffer.flush()


def word_before(line, character):
    lines = text.split("\n")
    s = lines[line][:character] if line < len(lines) else ""
    i = len(s)
    while i > 0 and (s[i - 1].isalnum() or s[i - 1] == "_"):
        i -= 1
    return s[i:], i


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
    if method == "textDocument/didOpen":
        text = msg["params"]["textDocument"]["text"]
    elif method == "textDocument/didChange":
        text = msg["params"]["contentChanges"][-1]["text"]
    if "id" not in msg or method is None:
        continue
    result = None
    if method == "initialize":
        caps = msg["params"]["capabilities"]["textDocument"]["completion"]["completionItem"]
        snippets = caps.get("snippetSupport") is True
        result = {"capabilities": {"textDocumentSync": 1,
                                   "completionProvider": {"triggerCharacters": ["."], "resolveProvider": True}}}
    elif method == "textDocument/completion":
        time.sleep(delay)
        asked += 1
        pos = msg["params"]["position"]
        word, start = word_before(pos["line"], pos["character"])
        items = []
        for name, kind, snippet, detail in NAMES:
            if not name.startswith(word):
                continue
            item = {"label": name, "kind": kind, "detail": detail, "sortText": name, "data": name,
                    "textEdit": {"range": {"start": {"line": pos["line"], "character": start}, "end": pos},
                                 "newText": name}}
            if snippet and snippets:
                item["insertTextFormat"] = 2
                item["textEdit"]["newText"] = snippet
            items.append(item)
        short = len(word) < 3
        result = {"isIncomplete": short and len(items) > 2, "items": items[:2] if short else items}
    elif method == "completionItem/resolve":
        result = dict(msg["params"])
        result["documentation"] = "Says %s, asked %d times." % (result["label"], asked)
    send({"jsonrpc": "2.0", "id": msg["id"], "result": result})
