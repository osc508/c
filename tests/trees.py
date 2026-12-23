#!/usr/bin/env python3
"""Runs the spec's shared examples of trees and what's sent for them.

trees.json is a copy of
https://github.com/osc508/spec/blob/main/tests/trees.json.
"""
import json
import pathlib
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
STATES = {False: 1, True: 2, "mixed": 3}


def text(value):
    return "x" + value.encode().hex()


def add(element, depth):
    """The commands that add an element as the examples write it."""
    fields = dict(element)
    children = fields.pop("children", [])
    yield f"add {depth} {fields.pop('role')} {text(fields.pop('key', ''))}"
    if fields.keys() & {"num", "min", "max"}:
        yield "number " + " ".join(str(fields.pop(name, "nan")) for name in ("num", "min", "max"))
    if fields.keys() & {"row", "col"}:
        yield f"cell {fields.pop('row', -1)} {fields.pop('col', -1)}"
    for name, value in fields.items():
        if name == "actions":
            yield from (f"action {action}" for action in value)
        elif name == "custom_actions":
            yield from (f"custom_action {action['id']} {text(action['label'])}" for action in value)
        elif name in ("labelled_by", "described_by", "controls"):
            yield from (f"{name} {text(key)}" for key in value)
        elif name in ("selected", "checked", "expanded", "pressed"):
            yield f"{name} {STATES[value]}"
        elif name == "sel":
            yield f"sel {value['anchor']} {value['focus']}"
        elif name == "bounds":
            yield "bounds " + " ".join(map(str, value))
        elif name == "live":
            yield f"live {value}"
        elif isinstance(value, bool):
            if value:
                yield name
        else:
            yield f"{name} {text(value) if isinstance(value, str) else value}"
    for child in children:
        yield from add(child, depth + 1)


def publish(tree):
    yield "tree"
    if "focus" in tree:
        yield f"tree_focus {text(tree['focus'])}"
    if tree.get("presentation") == "supplement":
        yield "supplement"
    if tree.get("region"):
        # The library counts the cursor's row from 1.
        yield f"region {tree['region']['rows']} {tree['region'].get('cursor', -1) + 1}"
    yield from add(tree["root"], 0)
    yield "publish"


examples = json.loads((HERE / "trees.json").read_text(encoding="utf-8"))
commands = []
for example in examples:
    commands += ["session", *publish(example["tree"])]
    if "then" in example:
        commands += publish(example["then"])
out = subprocess.run([sys.argv[1]], input="\n".join(commands) + "\n", stdout=subprocess.PIPE, text=True, check=True)
lines = iter(out.stdout.splitlines())


def published():
    sent, format = (bytes.fromhex(word[1:]).decode() for word in next(lines).split())
    return json.loads(sent) if sent else None, format


failed = 0
for example in examples:
    want = [(example["update"], example["format"])]
    got = [published()]
    if "then" in example:
        want.append(example["change"])
        got.append(published()[0])
    if got != want:
        failed += 1
        print(f"FAIL {example['name']}: got {got!r}, want {want!r}")
print(f"shared trees: {len(examples) - failed} of {len(examples)} passed")
sys.exit(failed > 0)
