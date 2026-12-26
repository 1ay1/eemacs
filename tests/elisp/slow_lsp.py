#!/usr/bin/env python3
"""A language server that is slow on purpose: argv[1] seconds before it answers
`initialize`, argv[2] before every later request."""
import json
import sys
import time

start, later = float(sys.argv[1]), float(sys.argv[2])
while True:
    length = 0
    while True:
        line = sys.stdin.buffer.readline()
        if not line:
            sys.exit(0)
        line = line.strip()
        if not line:
            break
        if line.lower().startswith(b"content-length:"):
            length = int(line.split(b":")[1])
    msg = json.loads(sys.stdin.buffer.read(length))
    if msg.get("method") == "exit":
        sys.exit(0)
    if "id" not in msg or "method" not in msg:
        continue
    first = msg["method"] == "initialize"
    time.sleep(start if first else later)
    result = {"capabilities": {"definitionProvider": True, "documentFormattingProvider": True,
                               "completionProvider": {}, "textDocumentSync": 1}} if first else None
    body = json.dumps({"jsonrpc": "2.0", "id": msg["id"], "result": result}).encode()
    sys.stdout.buffer.write(b"Content-Length: %d\r\n\r\n" % len(body) + body)
    sys.stdout.buffer.flush()
