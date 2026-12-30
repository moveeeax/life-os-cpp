#!/usr/bin/env bash
# Assemble docs/openapi.yaml from docs/openapi/base.yaml (what is shared),
# src/core/{auth,account,admin,system}/openapi.yaml and src/modules/<name>/openapi.yaml
# (the paths of a section or module and the schemas only it uses). The assembled file is committed; the drift, breaking and
# generated-file gates read it. Edit the sources, never the result.
#
# The merge is textual (no YAML library): base blocks first, then the modules
# in name order, under `components.schemas` and `paths`. A path or schema that
# two sources declare fails the run.
#
# Usage: ./scripts/assemble-openapi.sh            write docs/openapi.yaml
#        ./scripts/assemble-openapi.sh --check    fail if it is out of date
set -euo pipefail

REPO="${REPO_ROOT:-$(cd "$(dirname "$0")/.." && pwd)}"

python3 -I - "$REPO" "${1:-}" <<'PY'
import glob
import os
import re
import sys

repo, mode = sys.argv[1], sys.argv[2]
if mode not in ("", "--check"):
    sys.exit("usage: assemble-openapi.sh [--check]")

SCHEMAS, PATHS = "  schemas:\n", "paths:\n"


def read(rel):
    with open(os.path.join(repo, rel), encoding="utf-8") as fh:
        return fh.read()


def split(rel):
    """(preamble, schemas text, paths text) of one source."""
    text = read(rel)
    if not text.endswith("\n"):
        text += "\n"
    head, sep, paths = text.partition("\n" + PATHS)
    if not sep:
        head, paths = text, ""
    else:
        head += "\n"
    preamble, sep, schemas = head.partition("\n" + SCHEMAS)
    if not sep:
        preamble, schemas = head, ""
    else:
        preamble += "\n" + SCHEMAS
    return preamble, schemas, paths


base = "docs/openapi/base.yaml"
# The sections of the base template, then the modules.
modules = [f"src/core/{s}/openapi.yaml" for s in ("auth", "account", "admin", "system")
           if os.path.isfile(os.path.join(repo, "src", "core", s, "openapi.yaml"))]
modules += sorted(glob.glob("src/modules/*/openapi.yaml", root_dir=repo))
preamble, schemas, paths = split(base)
if not preamble.endswith(SCHEMAS):
    sys.exit("assemble-openapi: %s has no components.schemas" % base)
seen = {}


def claim(rel, kind, pattern, text):
    for key in re.findall(pattern, text, re.M):
        if (kind, key) in seen:
            sys.exit("assemble-openapi: %s %s is in both %s and %s" % (kind, key, seen[(kind, key)], rel))
        seen[(kind, key)] = rel


parts = [(base, schemas, paths)]
for rel in modules:
    head, module_schemas, module_paths = split(rel)
    stray = [l for l in head.splitlines() if l.strip() and not l.startswith("#") and l not in ("components:", "  schemas:")]
    if stray:
        sys.exit("assemble-openapi: %s holds only components.schemas and paths, found %r" % (rel, stray[0]))
    parts.append((rel, module_schemas, module_paths))
for rel, module_schemas, module_paths in parts:
    claim(rel, "schema", r"^    ([A-Za-z0-9_.-]+):", module_schemas)
    claim(rel, "path", r"^  (/\S*):", module_paths)

out = preamble + "".join(p[1].rstrip("\n") + "\n" for p in parts if p[1].strip())
out += PATHS + "".join(p[2].rstrip("\n") + "\n" for p in parts if p[2].strip())

target = os.path.join(repo, "docs/openapi.yaml")
if mode == "--check":
    if read("docs/openapi.yaml") != out:
        sys.exit("✗ docs/openapi.yaml differs from its sources: edit docs/openapi/base.yaml or "
                 "src/modules/<name>/openapi.yaml, then run scripts/assemble-openapi.sh")
    print("✓ docs/openapi.yaml matches its %d source(s)" % len(parts))
else:
    with open(target, "w", encoding="utf-8") as fh:
        fh.write(out)
    print("assemble-openapi: wrote docs/openapi.yaml from %d source(s)" % len(parts))
PY
