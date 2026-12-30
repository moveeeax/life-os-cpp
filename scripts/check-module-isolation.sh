#!/usr/bin/env bash
# Modules do not know each other (docs/REFACTORING.md §1, §5). Fails when
#   * a file under src/modules/<a>/ includes a header of module <b>;
#   * the base template, src/platform, src/platform/http or src/app includes a module header
#     (only src/app may);
#   * SQL names a moved table by its old name, which is only a view left for
#     the previous release;
#   * a module's migration names another module's schema, or creates a table
#     outside its own;
#   * src/app includes anything of a module but its module.hpp, from Modules.cpp;
#   * SQL outside a module names one of its tables (a module's tables live in
#     the schema named after it);
# No allowlist.
#
# Usage: scripts/check-module-isolation.sh
# Exit: 0 isolated, 1 violations.
set -euo pipefail
cd "${REPO_ROOT:-$(dirname "${BASH_SOURCE[0]}")/..}"

python3 -I - <<'PY'
import glob, os, re, sys

# Migrations in migrations/ up to this number created the tables that have since
# moved into module schemas; a later one there is the base template's.
BASE_TABLES_UP_TO = 90

modules = sorted(os.path.basename(p) for p in glob.glob("src/modules/*") if os.path.isdir(p))
# The old names, read from the migrations that moved the tables.
legacy = {}
for path in glob.glob("src/modules/*/migrations/001_schema.sql"):
    module = path.split("/")[2]
    for schema, old, _ in re.findall(r"\('(public|mi)', '([a-z_0-9]+)', '([a-z_0-9]+)'\)", open(path).read()):
        legacy[old if schema == "public" else f"{schema}.{old}"] = module

errors = []
sql = re.compile(r"\b(?:FROM|JOIN|INTO|UPDATE|USING|TABLE(?: IF EXISTS)?|REFERENCES)\s+((?:[a-z_]+\.)?[a-z_0-9]+)")
include = re.compile(r'^\s*#include\s+"modules/([a-z_0-9]+)/', re.M)


def check_names(path, code, me):
    for found in sql.finditer(code):
        name = found.group(1).removeprefix("public.")
        schema = name.split(".")[0] if "." in name else None
        if schema in modules and schema != me:
            errors.append(f"{path}: SQL names {name}, a table of module {schema}")
        elif name in legacy:
            errors.append(f"{path}: SQL names {name}, the old name of a table of module {legacy[name]}")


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
    check_names(path, re.sub(r"/\*.*?\*/|^\s*//[^\n]*", "", text, flags=re.S | re.M), me)


def statements(path):
    return re.sub(r"--[^\n]*", "", open(path, encoding="utf-8").read())


created = r"CREATE TABLE (?:IF NOT EXISTS\s+)?([a-z_0-9.]+)"
for path in sorted(glob.glob("src/modules/*/migrations/*.sql")):
    me = path.split("/")[2]
    text = statements(path)
    for other in modules:
        if other != me and re.search(rf"\b(?:SCHEMA\s+{other}\b|{other}\.[a-z_])", text):
            errors.append(f"{path}: names the schema of module {other}")
    for table in re.findall(created, text):
        if not table.startswith(f"{me}."):
            errors.append(f"{path}: creates {table} outside the schema {me}")

for path in sorted(glob.glob("migrations/*.sql")):
    if int(path.split("/")[1].split("_")[0]) <= BASE_TABLES_UP_TO:
        continue
    check_names(path, statements(path), None)

for e in sorted(set(errors)):
    print(f"ERROR: {e}")
if errors:
    sys.exit(1)
print(f"✓ module isolation OK: {len(modules)} modules, no cross-module include or SQL")
PY
