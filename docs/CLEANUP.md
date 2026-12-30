# Cleanup subtasks

What could not be removed by deleting a file. Each is its own pull request.

| # | Task | Why | Watch out for |
|---|---|---|---|
| 1 | Drop `src/app/Endpoints.hpp`; `/` and `--print-routes` read Drogon's handler list, the drift gate compares the controllers with the spec | a route is declared three times | check `getHandlersInfo()` first; the descriptions on `/` go away |
| 2 | Stop committing `docs/openapi.yaml`, `tests/e2e/openapi.gen.json`, `schema.gen.ts`; build them | the three most changed files of the repository | the breaking-change gate must assemble the base spec itself; the frontend image needs the spec sources |
| 3 | Replace the edge list in `docs/module-deps.txt` with the layer rules; keep the list for `platform/` only | 400 lines that repeat the gate's rules | the cycle check must read the real includes |
| 4 | Namespaces follow directories (`Account::Module` for the module registry, `Core::` in `app/Runtime`, one `Api::` everywhere) | a name does not say where the code is | a large mechanical diff |
| 5 | Split `MoneyController.cpp`, `TravelController.cpp`, `FoodController.cpp` by resource | 900 to 1600 lines each | |
| 6 | `health` controllers include `platform/security/Permission.hpp`, not `Role.hpp` | the only module that reaches into `core/shared/users` | |
| 7 | Move single-owner frontend files to their owner (`usePagedQuery`, `PaginationFooter`, `lib/schemas/admin.ts` to `core/admin`; `chartTheme.ts` to `health`) | the shared folders hold private code | |
| 8 | Decide on `helm/cpp-env` (dev and stage umbrella chart, not used by production) | a fourth chart to keep in step | `check-helm-render.sh` and `check-version-sync.sh` read it |
| 9 | Rename the Secret `life-os-ani-agent` and the `ANI_TELEGRAM_*` variables to `TELEGRAM_*` | names of a removed feature | the Secret in the cluster has to be recreated at the same deploy |
