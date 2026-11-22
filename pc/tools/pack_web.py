#!/usr/bin/env python3
"""Puts the WebAssembly build inside the HTML page as base64, so the game is one file."""
import base64
import sys

shell, wasm, out = sys.argv[1:4]
html = open(shell, encoding="utf-8").read()
data = base64.b64encode(open(wasm, "rb").read()).decode()
assert "__WASM_BASE64__" in html
open(out, "w", encoding="utf-8").write(html.replace("__WASM_BASE64__", data))
print(f"{out}: {len(html) + len(data)} bytes")
