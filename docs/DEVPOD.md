# Build and debug in Kubernetes with DevPod

The workspace is a pod in the cluster. It holds the checkout on a PVC, builds
with the toolchain of the `devbox` image and runs the API, the worker or the
unit tests under gdb. Postgres, Redis and Mailpit run in the same namespace
and are reached by their service names. Your laptop only runs the IDE.

Layout:

- `docker/Dockerfile`, stage `devbox`: the builder (gcc-13, cmake, ninja, the
  prebuilt vcpkg world) plus gdb, gdbserver, psql and redis-cli.
- `.github/workflows/devbox-image.yml`: builds that stage natively on an arm64
  runner and pushes `ghcr.io/moveeeax/life-os-cpp/devbox:arm64`. The amd64
  `builder:cache` of `.devcontainer/devcontainer.json` is not used here: the
  cluster nodes are arm64.
- `.devcontainer/k8s/devcontainer.json`: the workspace definition (image,
  `PRESET=devcontainer`, service names, `SYS_PTRACE`).
- `helm/cpp-env/values-devpod.yaml`: the `cpp-env` umbrella with only the
  infrastructure, pinned to arm64. The api, worker and frontend subcharts stay
  at zero replicas, because the workspace runs them. A second API on the same
  database would compete with yours for migrations and jobs.
- `scripts/devpod-up.sh`: installs the environment, registers a DevPod
  provider instance and opens the workspace.

## Prerequisites

On the laptop: `devpod`, `helm`, `kubectl`, a kube context for the cluster
(`oci-k3s` by default, `DEVPOD_KUBE_CONTEXT` changes it), `openssl`.

In the cluster: the CloudNativePG operator (the chart's `pg` is a CNPG
`Cluster`), arm64 nodes, a default storage class for the PVCs. The script uses
the namespace `life-os-dev` and refuses `life-os`, the production one.

The first time, run the `devbox-image` workflow once (Actions, Run workflow)
after this change reaches master. A cold arm64 build compiles the vcpkg world
and takes as long as the release builder does; later runs reuse the cache.
GHCR may create the package as private. If the workspace pod ends in
`ImagePullBackOff`, make the `devbox` package public or give the provider a
pull secret (`KUBERNETES_PULL_SECRETS_ENABLED`).

## Start

```bash
scripts/devpod-up.sh
```

It generates `.devpod.env` once (gitignored, mode 600: the database and Redis
passwords and a JWT secret of the throwaway environment), runs
`helm upgrade --install`, waits for Postgres, Redis and Mailpit, creates the
DevPod provider `life-os-k8s` (a named copy of the `kubernetes` provider, so
its options do not touch your other workspaces) and runs `devpod up` on the
current branch of `origin`. The branch has to be pushed: the pod clones it.
To open a local path instead, set `DEVPOD_SOURCE=/path/to/checkout`.

Provider options the script sets: node selector `kubernetes.io/arch=arm64`,
resources `requests.cpu=4,requests.memory=8Gi,limits.memory=16Gi`, a 40Gi
volume, stop after 4 hours of inactivity. Change them with `DEVPOD_RESOURCES`,
`DEVPOD_DISK_SIZE`. The heavy test translation units peak at 1.5 to 2 GiB each
(`docs/TESTING.md`), so keep the memory limit at 8Gi or more.

## Build and debug

In the workspace:

```bash
cp .vscode/launch.devpod.json.sample .vscode/launch.json
cp .vscode/tasks.json.sample .vscode/tasks.json
make build-local            # Debug, build/devcontainer/
```

Then pick `API (gdb)`, `Worker (gdb)` or `Unit tests (gdb ...)` and press F5.
The API listens on 8080 in the pod; DevPod forwards 8080 and 9090 to the
laptop. The first start applies the migrations (`DB_MIGRATIONS_ENABLED=true`).

Useful in a terminal of the workspace:

```bash
PGPASSWORD=$DATABASE_PASSWORD psql -h pg-rw -U app app
redis-cli -h redis -a "$REDIS_PASSWORD"
make test-local NAME='Jobs*'        # integration tests need TEST_PG_HOST / TEST_REDIS_HOST
```

`AUTH_MODE` is `none` in the workspace. For the JWT mode set `AUTH_MODE=jwt`
in the launch configuration; `JWT_SECRET` is already in the pod environment.

The frontend is not part of this setup (the image has no Node). Run the SPA
on the laptop against the forwarded 8080, or extend the `devbox` stage.

## Stop and remove

```bash
scripts/devpod-up.sh stop       # the pod stops, the PVC with the build stays
scripts/devpod-up.sh destroy    # deletes the workspace and the helm release
kubectl --context oci-k3s delete namespace life-os-dev   # also the data
```

## Not verified

Written without access to a cluster or a DevPod install, so these points were
checked against the DevPod sources and docs only, not run: the provider
option names (`provider.yaml` of devpod-provider-kubernetes), the flags of
`devpod up` and `devpod provider add`, and that the Kubernetes driver turns
`capAdd` into pod capabilities (`pkg/driver/kubernetes/run.go`). Not checked
at all: that the debuggee inherits the pod environment inside VS Code
(`env | grep DATABASE` in a debug console tells), the CNPG operator in
`oci-k3s`, and the arm64 build of the `devbox` image.
