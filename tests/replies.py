#!/usr/bin/env python3
"""Runs the spec's shared examples of what a terminal sends.

replies.json is a copy of
https://github.com/osc508/spec/blob/main/tests/replies.json.
"""
import json
import pathlib
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent


def line(message):
    kind = message["kind"]
    if kind == "demand":
        return f"demand {message['reason']}"
    if kind == "idle":
        return "idle"
    if kind == "capabilities":
        return f"capabilities {message['chunk']} {message['message']} {message['nodes']}{' :k=' + message['key'] if 'key' in message else ''}"
    words = ["action", message["node"], message["action"]]
    words += [message[k] for k in ("custom_id", "anchor", "focus", "num") if k in message]
    if "value" in message:
        words.append(message["value"].encode().hex())
    return " ".join(map(str, words))


examples = json.loads((HERE / "replies.json").read_text())
lines = []
for example in examples:
    ids = [m["node"] for m in example["expect"] if "node" in m]
    lines.append(" ".join([
        str(ids[0] if ids else 6),
        "1" if example.get("node", {}).get("multiline") else "0",
        *(read.encode().hex() for read in example["reads"]),
    ]))
out = subprocess.run([sys.argv[1]], input="\n".join(lines) + "\n", capture_output=True, text=True, check=True)
failed = 0
for example, got in zip(examples, out.stdout.splitlines(), strict=True):
    want = "".join(line(m) + "|" for m in example["expect"])
    if got != want:
        failed += 1
        print(f"FAIL {example['name']}: got {got!r}, want {want!r}")
print(f"shared replies: {len(examples) - failed} of {len(examples)} passed")
sys.exit(failed > 0)
