#!/usr/bin/env bash
# Modules do not know each other (docs/REFACTORING.md §1, §5). Fails when
#   * a file under src/modules/<a>/ includes a header of module <b>;
#   * src/account, src/platform, src/http or src/api includes a module header
#     (only src/app may);
#   * src/app includes anything of a module but its module.hpp, from Modules.cpp;
#   * SQL outside a module names one of its tables (docs/module-tables.txt);
#   * a module creates no entry there for a table of a new migration.
# No allowlist.
#
# Usage: scripts/check-module-isolation.sh
# Exit: 0 isolated, 1 violations.
set -euo pipefail
cd "${REPO_ROOT:-$(dirname "${BASH_SOURCE[0]}")/..}"

python3 -I - <<'PY'
import glob, re, sys

# Migrations up to this number created tables of modules that are gone or of
# the base template; a later one must be listed or be one of these directories.
BASE_TABLES_UP_TO = 90

owner = {}
for line in open("docs/module-tables.txt"):
    line = line.split("#")[0].split()
    if len(line) == 2:
        owner[line[1]] = line[0]

errors = []
sql = re.compile(r"\b(?:FROM|JOIN|INTO|UPDATE|TABLE(?: IF EXISTS)?|REFERENCES)\s+((?:[a-z_]+\.)?[a-z_0-9]+)")
include = re.compile(r'^\s*#include\s+"modules/([a-z_0-9]+)/', re.M)

for path in sorted(glob.glob("src/**/*.?pp", recursive=True)):
    parts = path.split("/")
    top = parts[1]
    if top == "app":
        for found in re.findall(r'^\s*#include\s+"(modules/[^"]+)"', open(path, encoding="utf-8").read(), re.M):
            if path != "src/app/Modules.cpp" or not re.fullmatch(r"modules/[a-z_0-9]+/module\.hpp", found):
                errors.append(f"{path}: includes {found}; app/ knows a module through Modules.cpp only")
        continue
    if len(parts) < 3:
        continue
    me = parts[2] if top == "modules" else None
    text = open(path, encoding="utf-8").read()
    for found in include.finditer(text):
        other = found.group(1)
        if other != me:
            errors.append(f"{path}: includes a header of module {other}")
    # Comments name tables freely; only code counts.
    code = re.sub(r"/\*.*?\*/|^\s*//[^\n]*", "", text, flags=re.S | re.M)
    for found in sql.finditer(code):
        table = found.group(1).removeprefix("public.")
        other = owner.get(table)
        if other and other != me:
            errors.append(f"{path}: SQL names {table}, a table of module {other}")

for path in sorted(glob.glob("migrations/*.sql")):
    number = int(path.split("/")[1].split("_")[0])
    if number <= BASE_TABLES_UP_TO:
        continue
    text = re.sub(r"--[^\n]*", "", open(path, encoding="utf-8").read())
    for table in re.findall(r"CREATE TABLE (?:IF NOT EXISTS\s+)?([a-z_0-9.]+)", text):
        if table.removeprefix("public.") not in owner:
            errors.append(f"{path}: table {table} has no owner in docs/module-tables.txt")

for e in sorted(set(errors)):
    print(f"ERROR: {e}")
if errors:
    sys.exit(1)
print(f"✓ module isolation OK: {len(owner)} module tables, no cross-module include or SQL")
PY
