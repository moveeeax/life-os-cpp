#!/usr/bin/env bash
#
# Scaffold a full CRUD domain resource end to end, following docs/CONVENTIONS.md
# and the module layout of docs/ARCHITECTURE.md §4:
#   - src/modules/<module>/model/<Entity>.hpp                         (struct + from_row + to_json)
#   - src/modules/<module>/data/<Entity>Repository.hpp   (typed exceptions + find/list/count/create/remove,
#                                                         namespace Repositories::<Module>)
#   - src/modules/<module>/api/<Entity>sController.hpp + .cpp             (routes + declarations in the header, bodies in
#                                                         the .cpp: list/create/get/delete, with_repo_errors)
#   - wires the #include into the module's module.cpp
#   - adds the routes to Api::get_endpoints() in src/app/Endpoints.hpp
#   - appends a path block to docs/openapi.yaml whose responses reference a
#     components/schemas/<Entity> schema (inserted too)
#   - declares the include edges in docs/module-deps.txt
#   - tests/integration/test_<entity>.cpp     (Postgres/Redis-backed flow)
#   - tests/unit/test_<entity>_domain.cpp     (serialization; runs WITHOUT infra)
#
# Two shapes:
#   default       ADMIN-gated, global-scoped (admin sees/manages every row).
#   --owned       PER-USER: rows carry owner_id (FK to users), the controller
#             gates with API_REQUIRE_OWNER and scopes every repo call by the
#             caller via CrudBase find_owned/list_owned/count_owned — so it is
#             IDOR-safe by construction. Use this for anything a normal user owns.
#
# The generated code COMPILES as-is with a minimal {id, name, created_at}
# shape — edit the three files to add your real columns (keep struct /
# from_row / to_json / SQL in sync).
#
# Usage:
#   ./scripts/new-resource.sh <Entity> [--owned] [--module <name>]   # singular PascalCase
#   ./scripts/new-resource.sh Product                 # admin-gated, global, modules/products/
#   ./scripts/new-resource.sh Note --owned            # per-user, owner-scoped
#   ./scripts/new-resource.sh Trip --module travel    # the files join src/modules/travel/
#
# --module names the directory under src/modules/ (and the namespace
# Repositories::<Module>) the files go into (model/, data/, api/); the default is the plural
# of the entity (Product -> modules/products/, Repositories::Products).
#
set -euo pipefail

# --owned scaffolds a PER-USER resource: every row carries owner_id (FK to
# users), the controller gates with API_REQUIRE_OWNER and scopes every repo
# call by the caller, so one user can never touch another's rows.
# Without it you get the default ADMIN-gated, global-scoped resource.
OWNED=0
ENTITY=""
MODULE=""
while [[ $# -gt 0 ]]; do
    case "$1" in
    --owned) OWNED=1 ;;
    --module)
        if [[ $# -lt 2 ]]; then
            echo "ERROR: --module requires a value" >&2
            exit 2
        fi
        MODULE="$2"
        shift
        ;;
    --module=*) MODULE="${1#--module=}" ;;
    -*)
        echo "ERROR: unknown flag '$1'" >&2
        exit 2
        ;;
    *)
        if [[ -n "$ENTITY" ]]; then
            echo "ERROR: unexpected extra argument '$1'" >&2
            exit 2
        fi
        ENTITY="$1"
        ;;
    esac
    shift
done

if [[ -z "$ENTITY" ]]; then
    echo "Usage: $0 <Entity> [--owned] [--module <name>]   (singular PascalCase, e.g. Product)" >&2
    exit 2
fi
if [[ ! "$ENTITY" =~ ^[A-Z][A-Za-z0-9]+$ ]]; then
    echo "ERROR: entity must be PascalCase (e.g. Product), got '$ENTITY'" >&2
    exit 2
fi

ROOT="$(cd "$(dirname "$0")/.." && pwd)"

# Derivations: lower-case singular, naive plural (append s), table = plural.
LOWER="$(printf '%s' "$ENTITY" | tr '[:upper:]' '[:lower:]')"
PLURAL="${LOWER}s"
MODULE="${MODULE:-$PLURAL}"
# The table lives in the schema of its module.
TABLE="${MODULE}.${PLURAL}"
if [[ ! "$MODULE" =~ ^[a-z][a-z0-9_]*$ ]]; then
    echo "ERROR: --module must be lower snake_case [a-z0-9_], got '$MODULE'" >&2
    exit 2
fi
# The repository namespace: Repositories::<Module> (travel -> Travel, money -> Money).
MODULE_NS=""
for part in ${MODULE//_/ }; do
    first="$(printf '%s' "$part" | cut -c1 | tr '[:lower:]' '[:upper:]')"
    rest="$(printf '%s' "$part" | cut -c2-)"
    MODULE_NS+="${first}${rest}"
done
# API version prefix — see docs/ARCHITECTURE.md §7. Bumping the default
# major is a one-line edit here; routes are emitted correct-by-construction.
API_VERSION="v1"
API_PREFIX="/api/${API_VERSION}"
ROUTE="${API_PREFIX}/${PLURAL}"
CONTROLLER="${ENTITY}sController"

MODULE_DIR="$ROOT/src/modules/${MODULE}"
DOMAIN_FILE="$MODULE_DIR/model/${ENTITY}.hpp"
REPO_DIR="$MODULE_DIR/data"
REPO_FILE="$REPO_DIR/${ENTITY}Repository.hpp"
CTRL_FILE="$MODULE_DIR/api/${CONTROLLER}.hpp"
CTRL_CPP="$MODULE_DIR/api/${CONTROLLER}.cpp"
TEST_FILE="$ROOT/tests/integration/test_${LOWER}.cpp"
UNIT_TEST_FILE="$ROOT/tests/unit/test_${LOWER}_domain.cpp"
LINKER="$MODULE_DIR/module.cpp"
MODULES_CPP="$ROOT/src/app/Modules.cpp"
ENDPOINTS_HPP="$ROOT/src/app/Endpoints.hpp"
# The module's part of the spec; scripts/assemble-openapi.sh builds docs/openapi.yaml.
OPENAPI="$MODULE_DIR/openapi.yaml"
ASSEMBLED="$ROOT/docs/openapi.yaml"
DEPS="$ROOT/docs/module-deps.txt"

for f in "$DOMAIN_FILE" "$REPO_FILE" "$CTRL_FILE" "$CTRL_CPP"; do
    if [[ -e "$f" ]]; then
        echo "ERROR: $f already exists — refusing to overwrite" >&2
        exit 1
    fi
done

# ── Per-resource fragments, toggled by --owned ───────────────────────────
# Literal $1/$2 inside these values are NOT re-expanded by the <<EOF heredocs
# (single expansion pass), so they pass through to the generated SQL verbatim.
if [[ $OWNED -eq 1 ]]; then
    DOC_GATING="Owner-scoped (per-user): every row is scoped to the authenticated caller"
    OWNER_FIELD="    std::string owner_id;  // FK -> users.id (the authenticated caller)
"
    OWNER_FROMROW="        e.owner_id = row[\"owner_id\"].template as<std::string>();
"
    OWNER_TOJSON="        {\"owner_id\", e.owner_id},
"
    REPO_COLUMNS="id, owner_id, name, created_at"
    REPO_KOWNER="    static constexpr const char* kOwnerColumn = \"owner_id\";
"
    REPO_BASE="CrudBase<${ENTITY}Repository, Domain::${ENTITY}, std::string>"
    REPO_BASE_INCLUDE="#include \"platform/database/CrudBase.hpp\""
    REPO_CREATE_SIG="create(const std::string& name, const std::string& owner_id)"
    REPO_CREATE_SQL="INSERT INTO ${TABLE} (name, owner_id) VALUES (\$1, \$2) RETURNING "
    REPO_CREATE_ARGS="name, owner_id"
    REPO_REMOVE_SIG="remove(const std::string& id, const std::string& owner_id)"
    REPO_REMOVE_SQL="DELETE FROM ${TABLE} WHERE id = \$1 AND owner_id = \$2 RETURNING id"
    REPO_REMOVE_ARGS="id, owner_id"
    CTRL_GUARD_READ="API_REQUIRE_OWNER(req, callback, owner);"
    CTRL_GUARD_WRITE="API_REQUIRE_OWNER(req, callback, owner);"
    CTRL_LIST="repo.list_owned(owner, page.limit, page.offset)"
    CTRL_COUNT="repo.count_owned(owner)"
    CTRL_FIND="repo.find_owned(id, owner)"
    CTRL_CREATE="repo.create(body[\"name\"].get<std::string>(), owner)"
    CTRL_REMOVE="repo.remove(id, owner)"
    SUMMARY_GATE="owner-scoped"
    DESC_403="Forbidden"
    TEST_CASE="ListRequiresOwner"
    TEST_REQUEST="TestHelpers::make_request(Get)"
    TEST_ASSERT="    // Owner-scoped: an unauthenticated request has no principal, so the guard
    // rejects it with 401 — the proof the per-user gate is wired (no IDOR via a
    // missing identity). Authenticate via TestHelpers to exercise the 200 path.
    EXPECT_EQ(resp->statusCode(), k401Unauthorized);"
    UNIT_OWNER_SET="    e.owner_id = \"22222222-2222-2222-2222-222222222222\";
"
    UNIT_OWNER_ASSERT="    EXPECT_EQ(j[\"owner_id\"], e.owner_id);
"
else
    DOC_GATING="Admin-gated"
    OWNER_FIELD=""
    OWNER_FROMROW=""
    OWNER_TOJSON=""
    REPO_COLUMNS="id, name, created_at"
    REPO_KOWNER=""
    REPO_BASE="CrudBase<${ENTITY}Repository, Domain::${ENTITY}, std::string>"
    REPO_BASE_INCLUDE="#include \"platform/database/CrudBase.hpp\""
    REPO_CREATE_SIG="create(const std::string& name)"
    REPO_CREATE_SQL="INSERT INTO ${TABLE} (name) VALUES (\$1) RETURNING "
    REPO_CREATE_ARGS="name"
    REPO_REMOVE_SIG="remove(const std::string& id)"
    REPO_REMOVE_SQL="DELETE FROM ${TABLE} WHERE id = \$1 RETURNING id"
    REPO_REMOVE_ARGS="id"
    CTRL_GUARD_READ="API_REQUIRE_ADMIN(req, callback);"
    CTRL_GUARD_WRITE="API_REQUIRE_ADMIN(req, callback);"
    CTRL_LIST="repo.list(page.limit, page.offset)"
    CTRL_COUNT="repo.count()"
    CTRL_FIND="repo.find(id)"
    CTRL_CREATE="repo.create(body[\"name\"].get<std::string>())"
    CTRL_REMOVE="repo.remove(id)"
    SUMMARY_GATE="admin"
    DESC_403="Not an admin"
    TEST_CASE="ListReturnsEnvelope"
    TEST_REQUEST="TestHelpers::authed(TestFixtures::admin_principal())"
    TEST_ASSERT="    // CoreBackedTest runs auth.mode=jwt (see test_helpers.hpp), so the admin
    // guard is live — authenticate as admin to reach the handler.
    EXPECT_EQ(resp->statusCode(), k200OK);
    auto body = json::parse(std::string(resp->body()));
    EXPECT_TRUE(body.contains(\"data\"));
    EXPECT_TRUE(body.contains(\"total\"));"
    UNIT_OWNER_SET=""
    UNIT_OWNER_ASSERT=""
fi

# ── 1. Domain DTO ───────────────────────────────────────────────────────
mkdir -p "$(dirname "$DOMAIN_FILE")"
cat >"$DOMAIN_FILE" <<EOF
/**
 * @file ${ENTITY}.hpp
 * @brief ${ENTITY} domain model. Generated by scripts/new-resource.sh.
 *
 * Add your real columns below — keep the struct, from_row() and to_json()
 * in sync (each field appears in all three). Never serialize secrets in
 * to_json (see tests/unit/test_domain_serialization.cpp).
 */

#pragma once

#include <string>

#include <pqxx/pqxx>

#include <nlohmann/json.hpp>

namespace Domain {

struct ${ENTITY} {
    std::string id;          // UUID v4 (text)
${OWNER_FIELD}    std::string name;        // TODO: replace with your real columns
    std::string created_at;

    template <typename Row>
    static ${ENTITY} from_row(const Row& row) {
        ${ENTITY} e;
        e.id = row["id"].template as<std::string>();
${OWNER_FROMROW}        e.name = row["name"].template as<std::string>();
        e.created_at = row["created_at"].template as<std::string>();
        return e;
    }
};

inline void to_json(nlohmann::json& j, const ${ENTITY}& e) {
    j = nlohmann::json{
        {"id", e.id},
${OWNER_TOJSON}        {"name", e.name},
        {"created_at", e.created_at},
    };
}

}  // namespace Domain
EOF
echo "==> Created $DOMAIN_FILE"

# ── 2. Repository (src/modules/<module>/data/, namespace Repositories::<Module>) ──
mkdir -p "$REPO_DIR"
cat >"$REPO_FILE" <<EOF
/**
 * @file ${ENTITY}Repository.hpp
 * @brief All SQL touching \`${TABLE}\` lives here. Generated by
 *        scripts/new-resource.sh. Controllers never touch pqxx directly.
 */

#pragma once

#include <optional>
#include <string>
#include <vector>

#include <pqxx/pqxx>

#include "platform/database/Database.hpp"
#include "modules/${MODULE}/model/${ENTITY}.hpp"
${REPO_BASE_INCLUDE}
#include "platform/database/RepoErrors.hpp"
#include "platform/database/SqlErrors.hpp"

namespace Repositories::${MODULE_NS} {

// Derive from the generic repo bases so Api::with_repo_errors maps them to
// 409 / 404 instead of a bare 500 (see RepoErrors.hpp / HandlerSupport.hpp).
struct Duplicate${ENTITY} : ConflictError {
    Duplicate${ENTITY}() : ConflictError("${LOWER}_exists", "a ${LOWER} with that name already exists") {}
};

struct ${ENTITY}NotFound : NotFoundError {
    ${ENTITY}NotFound() : NotFoundError("${LOWER}") {}
};

class ${ENTITY}Repository : public ${REPO_BASE} {
public:
    // The CRTP base supplies the reads from these constants — only the
    // bespoke writes below are hand-written.
    static constexpr const char* kTable = "${TABLE}";
    static constexpr const char* kColumns = "${REPO_COLUMNS}";
    static constexpr const char* kIdColumn = "id";
    static constexpr const char* kOrderBy = "created_at DESC";
${REPO_KOWNER}
    Domain::${ENTITY} ${REPO_CREATE_SIG} {
        return detail::translate_sql(
            [&] {
                return Database::get().execute_write([&](auto& txn) {
                    auto r = txn.exec_params(
                        std::string("${REPO_CREATE_SQL}") + kColumns, ${REPO_CREATE_ARGS});
                    return Domain::${ENTITY}::from_row(r[0]);
                });
            },
            detail::throw_on<Duplicate${ENTITY}>("23505"));
    }

    void ${REPO_REMOVE_SIG} {
        Database::get().execute_write([&](auto& txn) {
            auto r = txn.exec_params("${REPO_REMOVE_SQL}", ${REPO_REMOVE_ARGS});
            if (r.empty())
                throw ${ENTITY}NotFound{};
            return 0;
        });
    }
};

}  // namespace Repositories::${MODULE_NS}
EOF
echo "==> Created $REPO_FILE"

# ── 3. Controller: routes + declarations in the .hpp, bodies in the .cpp ──
mkdir -p "$(dirname "$CTRL_FILE")"
cat >"$CTRL_FILE" <<EOF
/**
 * @file ${CONTROLLER}.hpp
 * @brief ${ROUTE}: ${ENTITY} CRUD routes. Generated by scripts/new-resource.sh.
 *        ${DOC_GATING}; follows docs/CONVENTIONS.md. Routes and declarations
 *        only; the bodies live in ${CONTROLLER}.cpp (docs/ARCHITECTURE.md §4).
 */

#pragma once

#include <functional>
#include <string>

#include <drogon/HttpController.h>

namespace Api {

using namespace drogon;

class ${CONTROLLER} : public HttpController<${CONTROLLER}> {
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(${CONTROLLER}::list${ENTITY}s, "${ROUTE}", Get);
    ADD_METHOD_TO(${CONTROLLER}::create${ENTITY}, "${ROUTE}", Post);
    ADD_METHOD_TO(${CONTROLLER}::get${ENTITY}, "${ROUTE}/{id}", Get);
    ADD_METHOD_TO(${CONTROLLER}::delete${ENTITY}, "${ROUTE}/{id}", Delete);
    METHOD_LIST_END

    using Callback = std::function<void(const HttpResponsePtr&)>;

    void list${ENTITY}s(const HttpRequestPtr& req, Callback&& callback);
    void create${ENTITY}(const HttpRequestPtr& req, Callback&& callback);
    void get${ENTITY}(const HttpRequestPtr& req, Callback&& callback, const std::string& id);
    void delete${ENTITY}(const HttpRequestPtr& req, Callback&& callback, const std::string& id);
};

}  // namespace Api
EOF
cat >"$CTRL_CPP" <<EOF
/**
 * @file ${CONTROLLER}.cpp
 * @brief ${ENTITY} CRUD handlers. Generated by scripts/new-resource.sh;
 *        compiled once into app_core.
 */

#include "modules/${MODULE}/api/${CONTROLLER}.hpp"

#include <string>

#include <drogon/drogon.h>

#include <nlohmann/json.hpp>

#include "platform/http/Guards.hpp"
#include "platform/http/HandlerSupport.hpp"
#include "platform/http/RequestUtils.hpp"
#include "platform/http/Validation.hpp"
#include "modules/${MODULE}/model/${ENTITY}.hpp"
#include "modules/${MODULE}/data/${ENTITY}Repository.hpp"
#include "platform/utils/ErrorResponse.hpp"

namespace Api {

namespace {

using json = nlohmann::json;
using Repositories::${MODULE_NS}::${ENTITY}Repository;

}  // namespace

void ${CONTROLLER}::list${ENTITY}s(const HttpRequestPtr& req, Callback&& callback) {
    ${CTRL_GUARD_READ}
    const auto page = parse_page_params(req, /*default_limit=*/50, /*max_limit=*/200);
    with_repo_errors(callback, "list${ENTITY}s", [&] {
        ${ENTITY}Repository repo;
        auto items = ${CTRL_LIST};
        long total = ${CTRL_COUNT};
        callback(Response::paginated(to_json_array(items), total, page.limit, page.offset));
    });
}

void ${CONTROLLER}::create${ENTITY}(const HttpRequestPtr& req, Callback&& callback) {
    ${CTRL_GUARD_WRITE}
    json body;
    if (!parse_object(req, body, callback)) {
        return;
    }
    Validation::Errors errs;
    Validation::require(errs, body, "name");
    Validation::string_length(errs, body, "name", 1, 255);
    if (errs.any()) {
        callback(Validation::response_400(errs));
        return;
    }
    with_repo_errors(callback, "create${ENTITY}", [&] {
        ${ENTITY}Repository repo;
        auto created = ${CTRL_CREATE};
        callback(Response::created({{"data", json(created)}}));
    });
}

void ${CONTROLLER}::get${ENTITY}(const HttpRequestPtr& req, Callback&& callback, const std::string& id) {
    ${CTRL_GUARD_READ}
    if (!require_valid_uuid(id, callback)) {
        return;
    }
    with_repo_errors(callback, "get${ENTITY}", [&] {
        ${ENTITY}Repository repo;
        auto found = ${CTRL_FIND};
        if (!found) {
            callback(ErrorResponse::not_found("${LOWER}"));
            return;
        }
        callback(Response::ok({{"data", json(*found)}}));
    });
}

void ${CONTROLLER}::delete${ENTITY}(const HttpRequestPtr& req, Callback&& callback, const std::string& id) {
    ${CTRL_GUARD_WRITE}
    if (!require_valid_uuid(id, callback)) {
        return;
    }
    with_repo_errors(callback, "delete${ENTITY}", [&] {
        ${ENTITY}Repository repo;
        ${CTRL_REMOVE};
        callback(Response::ok({{"message", "${ENTITY} deleted"}}));
    });
}

}  // namespace Api
EOF
echo "==> Created $CTRL_FILE and $CTRL_CPP"

# ── 4. Link the controller (the module's module.cpp) ────────────────────
if [[ ! -f "$LINKER" ]]; then
    cat >"$MODULE_DIR/module.hpp" <<EOF
/**
 * @file module.hpp
 * @brief The ${MODULE} module as the base template sees it (core/shared/module/Module.hpp).
 */

#pragma once

#include "core/shared/module/Module.hpp"

namespace Modules {

const Account::Module& ${MODULE}();

}  // namespace Modules
EOF
    cat >"$LINKER" <<EOF
/**
 * @file module.cpp
 * @brief The registration point of the ${MODULE} module. Including the controller
 *        headers here links their routes into the binaries.
 */

#include "modules/${MODULE}/module.hpp"

namespace Modules {

const Account::Module& ${MODULE}() {
    // No switch yet: add one to platform/utils/Modules.hpp and name it here instead of nullptr.
    static const Account::Module module{"${MODULE}", nullptr};
    return module;
}

}  // namespace Modules
EOF
    python3 -I - "$MODULES_CPP" "$MODULE" <<'PY'
import sys
path, module = sys.argv[1:]
text = open(path, encoding="utf-8").read()
text = text.replace("\nnamespace Core {", '#include "modules/%s/module.hpp"\n\nnamespace Core {' % module, 1)
text = text.replace('module.hpp"\n\n#include "modules/%s/' % module, 'module.hpp"\n#include "modules/%s/' % module)
text = text.replace("    };\n", "        &Modules::%s(),\n    };\n" % module, 1)
open(path, "w", encoding="utf-8").write(text)
PY
    echo "==> Created module ${MODULE} and listed it in $MODULES_CPP"
fi
if ! grep -q "#include \"modules/${MODULE}/api/${CONTROLLER}.hpp\"" "$LINKER"; then
    python3 -I - "$LINKER" "$MODULE" "$CONTROLLER" <<'PY'
import sys
path, module, controller = sys.argv[1:]
text = open(path, encoding="utf-8").read()
own = '#include "modules/%s/module.hpp"\n' % module
text = text.replace(own, own + '\n#include "modules/%s/api/%s.hpp"\n' % (module, controller), 1)
open(path, "w", encoding="utf-8").write(text)
PY
    echo "==> Added #include to $LINKER"
fi

# ── 5. Routes into get_endpoints() (Endpoints.hpp) ──────────────────────
add_route() {
    local method="$1" path="$2" desc="$3"
    local row="        {\"${method}\", \"${path}\", \"${desc}\"},"
    if grep -qF "\"${method}\", \"${path}\"" "$ENDPOINTS_HPP"; then return; fi
    awk -v row="$row" '
        /^    };$/ && !done && seen { print row; done=1 }
        /inline const std::vector<EndpointInfo>& get_endpoints/ { seen=1 }
        { print }
    ' "$ENDPOINTS_HPP" >"$ENDPOINTS_HPP.tmp" && mv "$ENDPOINTS_HPP.tmp" "$ENDPOINTS_HPP"
    if ! grep -qF "\"${method}\", \"${path}\"" "$ENDPOINTS_HPP"; then
        echo "ERROR: failed to insert route ${method} ${path} into Endpoints.hpp — add by hand" >&2
        exit 1
    fi
}
add_route "GET" "${ROUTE}" "List ${PLURAL}"
add_route "POST" "${ROUTE}" "Create ${LOWER}"
add_route "GET" "${ROUTE}/{id}" "Get ${LOWER}"
add_route "DELETE" "${ROUTE}/{id}" "Delete ${LOWER}"
echo "==> Added 4 routes to $ENDPOINTS_HPP"

# ── 6. OpenAPI: the paths, and the ${ENTITY} schema they reference ──────
# Every success response references components/schemas/${ENTITY}: a
# schema-less `{ description: OK }` generates no frontend type and lets the
# handler's shape drift unseen.
if [[ ! -f "$OPENAPI" ]]; then
    printf '# The %s module%ss part of docs/openapi.yaml (scripts/assemble-openapi.sh).\ncomponents:\n  schemas:\npaths:\n' "$MODULE" "'" >"$OPENAPI"
elif ! grep -q '^  schemas:$' "$OPENAPI"; then
    awk '/^paths:$/ && !done { print "components:"; print "  schemas:"; done=1 } { print }' "$OPENAPI" >"$OPENAPI.tmp" &&
        mv "$OPENAPI.tmp" "$OPENAPI"
fi
if ! grep -qE "^    ${ENTITY}:$" "$ASSEMBLED"; then
    SCHEMA_TMP="$(mktemp)"
    {
        printf '    %s:\n' "$ENTITY"
        printf '      type: object\n'
        printf '      required: [id, name, created_at]\n'
        printf '      properties:\n'
        printf '        id: { type: string, format: uuid }\n'
        if [[ $OWNED -eq 1 ]]; then
            printf '        owner_id: { type: string, format: uuid }\n'
        fi
        printf '        name: { type: string }\n'
        printf '        created_at: { type: string, format: date-time }\n'
    } >"$SCHEMA_TMP"
    awk -v schemafile="$SCHEMA_TMP" '
        { print }
        /^  schemas:$/ && !done {
            while ((getline sline < schemafile) > 0) print sline;
            close(schemafile);
            done=1
        }
    ' "$OPENAPI" >"$OPENAPI.tmp" && mv "$OPENAPI.tmp" "$OPENAPI"
    rm -f "$SCHEMA_TMP"
    if grep -qE "^    ${ENTITY}:$" "$OPENAPI"; then
        echo "==> Added components/schemas/${ENTITY} to $OPENAPI"
    else
        echo "ERROR: no '  schemas:' anchor in $OPENAPI — add components/schemas/${ENTITY} by hand" >&2
        exit 1
    fi
fi
if ! grep -q "^  ${ROUTE}:" "$ASSEMBLED"; then
    cat >>"$OPENAPI" <<EOF
  ${ROUTE}:
    get:
      summary: List ${PLURAL} (${SUMMARY_GATE}; offset-paginated)
      tags: [${PLURAL}]
      security: [{ BearerAuth: [] }]
      parameters:
        - { name: limit,  in: query, schema: { type: integer, minimum: 1, maximum: 200, default: 50 } }
        - { name: offset, in: query, schema: { type: integer, minimum: 0, default: 0 } }
      responses:
        '200':
          description: A page of ${PLURAL}
          content:
            application/json:
              schema:
                type: object
                required: [data, total, limit, offset]
                properties:
                  data: { type: array, items: { \$ref: '#/components/schemas/${ENTITY}' } }
                  total: { type: integer }
                  limit: { type: integer }
                  offset: { type: integer }
        '403': { description: ${DESC_403} }
    post:
      summary: Create ${LOWER} (${SUMMARY_GATE})
      tags: [${PLURAL}]
      security: [{ BearerAuth: [] }]
      requestBody:
        required: true
        content:
          application/json:
            schema:
              type: object
              required: [name]
              properties: { name: { type: string, minLength: 1, maxLength: 255 } }
      responses:
        '201':
          description: Created
          content:
            application/json:
              schema:
                type: object
                required: [data]
                properties:
                  data: { \$ref: '#/components/schemas/${ENTITY}' }
        '400': { description: Validation failed }
        '403': { description: ${DESC_403} }
        '409': { description: Already exists }
  ${ROUTE}/{id}:
    parameters:
      - { name: id, in: path, required: true, schema: { type: string, format: uuid } }
    get:
      summary: Get ${LOWER} (${SUMMARY_GATE})
      tags: [${PLURAL}]
      security: [{ BearerAuth: [] }]
      responses:
        '200':
          description: The ${LOWER}
          content:
            application/json:
              schema:
                type: object
                required: [data]
                properties:
                  data: { \$ref: '#/components/schemas/${ENTITY}' }
        '404': { description: Not found }
    delete:
      summary: Delete ${LOWER} (${SUMMARY_GATE})
      tags: [${PLURAL}]
      security: [{ BearerAuth: [] }]
      responses:
        '200':
          description: Deleted
          content:
            application/json:
              schema:
                type: object
                required: [message]
                properties:
                  message: { type: string }
        '404': { description: Not found }
EOF
    echo "==> Appended OpenAPI block to $OPENAPI"
fi
REPO_ROOT="$ROOT" "$ROOT/scripts/assemble-openapi.sh"

# ── 6b. Include edges of the generated files (docs/module-deps.txt) ───────
# Appended, never re-sorted; scripts/check-module-deps.sh verifies them.
M="modules/${MODULE}"
for edge in "$M/api -> $M/data" "$M/api -> $M/model" "$M/api -> platform/http" "$M/api -> platform/utils" \
    "$M/data -> $M/model" "$M/data -> platform/database" \
    "app -> $M" "$M -> core/shared/module" "$M -> $M/api"; do
    if ! grep -qxF "$edge" "$DEPS"; then
        printf '%s\n' "$edge" >>"$DEPS"
        echo "==> docs/module-deps.txt: added '$edge'"
    fi
done

# ── 7. Integration test skeleton ────────────────────────────────────────
if [[ ! -e "$TEST_FILE" ]]; then
    cat >"$TEST_FILE" <<EOF
/**
 * @file test_${LOWER}.cpp
 * @brief Integration tests for ${CONTROLLER}. Generated by new-resource.sh.
 *        Fill in once the migration + real columns exist.
 *
 * NB: this file lives in tests/integration/, so CMake's CONFIGURE_DEPENDS glob
 * compiles it automatically — there is no bucket list to register it in. It
 * needs a '${TABLE}' table (the co-generated migration creates the stub).
 */

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "modules/${MODULE}/api/${CONTROLLER}.hpp"
#include "test_fixtures.hpp"
#include "test_helpers.hpp"

using json = nlohmann::json;
using namespace drogon;

namespace {

class ${ENTITY}sFlowTest : public TestHelpers::CoreBackedTest {
protected:
    Api::${CONTROLLER} controller;
    std::string config_file_name() const override { return "${LOWER}_flow_test_config.json"; }
    void config_overrides(json& cfg) override {
        cfg["database"]["migrations_enabled"] = true;
        cfg["database"]["migrations_dir"] = "migrations";
    }
};

TEST_F(${ENTITY}sFlowTest, ${TEST_CASE}) {
    HttpResponsePtr resp;
    controller.list${ENTITY}s(${TEST_REQUEST}, [&](const HttpResponsePtr& r) { resp = r; });
    ASSERT_NE(resp, nullptr);
${TEST_ASSERT}
}

}  // namespace
EOF
    echo "==> Created $TEST_FILE"
fi

# ── 7b. Unit test (domain serialization — NO Postgres/Redis) ─────────────
# A fast test that runs in the UNIT bucket, so it executes even where the
# integration infra is absent (where CoreBackedTest skips). Catches to_json /
# field drift and is the place to assert no secret is serialized.
if [[ ! -e "$UNIT_TEST_FILE" ]]; then
    cat >"$UNIT_TEST_FILE" <<EOF
/**
 * @file test_${LOWER}_domain.cpp
 * @brief Unit tests for Domain::${ENTITY} (serialization). No infra — runs in
 *        the unit bucket. Generated by scripts/new-resource.sh.
 */

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "modules/${MODULE}/model/${ENTITY}.hpp"

using json = nlohmann::json;

TEST(${ENTITY}Domain, ToJsonSerializesEveryField) {
    Domain::${ENTITY} e;
    e.id = "11111111-1111-1111-1111-111111111111";
${UNIT_OWNER_SET}    e.name = "example";
    e.created_at = "2026-01-01T00:00:00Z";

    json j = e;  // ADL to_json

    EXPECT_EQ(j["id"], e.id);
${UNIT_OWNER_ASSERT}    EXPECT_EQ(j["name"], e.name);
    EXPECT_EQ(j["created_at"], e.created_at);
    // NEVER serialize secrets in to_json. If you add a sensitive field, assert
    // it is ABSENT here (see tests/unit/test_domain_serialization.cpp).
}
EOF
    echo "==> Created $UNIT_TEST_FILE"
fi

# ── 8. Migration (CREATE TABLE + updated_at trigger) ────────────────────
# Co-generate the table the repo/DTO above reference, so the scaffold is not
# left pointing at a non-existent table. new-migration.sh --table emits the
# stub shape (id/name/created_at/updated_at) plus a trigger wired to the shared
# touch_updated_at() from migrations/000_updated_at_trigger.sql.
if grep -rqE "name[ '\"]*=*[ '\"]*${PLURAL}_table" "$ROOT/migrations" 2>/dev/null ||
        [[ -n "$(find "$MODULE_DIR/migrations" -maxdepth 1 -name "*_${PLURAL}*.sql" -print -quit)" ]]; then
    echo "==> Migration for '${PLURAL}' already exists — skipping"
else
    "$ROOT/scripts/new-migration.sh" "add_${PLURAL}_table" --table "${PLURAL}" --module "${MODULE}"
    if [[ $OWNED -eq 1 ]]; then
        # The repo/controller above scope by owner_id — make the schema match:
        # inject the FK column (after id) and an index for the per-user lookups.
        MIG_FILE="$(find "$MODULE_DIR/migrations" -maxdepth 1 -name "*_add_${PLURAL}_table.sql" | sort | tail -1)"
        if [[ -n "$MIG_FILE" ]]; then
            perl -i -pe 's/^(\s*id\s+UUID PRIMARY KEY DEFAULT gen_random_uuid\(\),)/$1\n    owner_id   UUID        NOT NULL REFERENCES users(id) ON DELETE CASCADE,/' "$MIG_FILE"
            printf '\nCREATE INDEX IF NOT EXISTS idx_%s_owner_id ON %s(owner_id);\n' "${PLURAL}" "${TABLE}" >>"$MIG_FILE"
            echo "==> --owned: added owner_id FK + index to $(basename "$MIG_FILE")"
        fi
    fi
fi

cat <<EOF

Done. Next steps (manual):
  1. Edit src/modules/${MODULE}/model/${ENTITY}.hpp + data/${ENTITY}Repository.hpp
     for your real columns, mirror them in components/schemas/${ENTITY}
     (src/modules/${MODULE}/openapi.yaml, then scripts/assemble-openapi.sh) and in the generated migration (the table ships
     with the stub {id, name, created_at, updated_at} shape).
  2. Nothing to register: src/**/*.cpp and tests/integration/ are globbed by
     directory, so the .cpp and the new suite compile as-is.
     ./scripts/check-test-buckets.sh just verifies the suite sits in the
     right bucket (no name clash with a unit suite).
  3. clang-format -i the generated C++ files; ./scripts/check-module-deps.sh.
  4. Frontend: types via 'make frontend-gen-api', page under src/core/admin/pages/.
  5. Verify:  ./scripts/check-openapi-drift.sh  &&  make test
EOF

if [[ $OWNED -eq 1 ]]; then
    cat <<EOF
  --owned note: the table has a FK owner_id -> users(id) ON DELETE CASCADE.
     Test fixtures that TRUNCATE users must use 'TRUNCATE users CASCADE' (or
     truncate ${TABLE} too) — a plain TRUNCATE of a referenced table errors.
     Owner-scoped endpoints require AUTH_MODE != none (they need an identity).
EOF
fi
