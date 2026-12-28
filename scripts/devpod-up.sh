#!/usr/bin/env bash
# Bring up a DevPod workspace in Kubernetes: build and run under the debugger
# next to its own Postgres/Redis/Mailpit. docs/DEVPOD.md explains the layout.
#
#   scripts/devpod-up.sh [up]       env (helm cpp-env) + provider + workspace
#   scripts/devpod-up.sh env        only the helm environment
#   scripts/devpod-up.sh stop       stop the workspace pod (the PVC stays)
#   scripts/devpod-up.sh destroy    delete the workspace and uninstall the env
#
# Knobs (environment):
#   DEVPOD_KUBE_CONTEXT  kube context                     (default oci-k3s)
#   DEVPOD_NAMESPACE     namespace of env + workspace     (default life-os-dev)
#   DEVPOD_RELEASE       helm release name                (default life-os-dev)
#   DEVPOD_WORKSPACE     workspace id                     (default life-os-cpp)
#   DEVPOD_SOURCE        what to open: a git URL[@branch] (default: origin at
#                        the current branch; it must be pushed) or a local path
#   DEVPOD_IDE           vscode | openvscode | goland ... (default vscode)
#   DEVPOD_RESOURCES     workspace container resources
#                        (default requests.cpu=4,requests.memory=8Gi,limits.memory=16Gi)
#   DEVPOD_DISK_SIZE     workspace PVC size               (default 40Gi)
#
# The credentials of the throwaway env live in .devpod.env (gitignored, mode
# 600), generated on the first run and passed to the workspace with
# --workspace-env-file. The script refuses the production namespace.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CONTEXT="${DEVPOD_KUBE_CONTEXT:-oci-k3s}"
NAMESPACE="${DEVPOD_NAMESPACE:-life-os-dev}"
RELEASE="${DEVPOD_RELEASE:-life-os-dev}"
WORKSPACE="${DEVPOD_WORKSPACE:-life-os-cpp}"
IDE="${DEVPOD_IDE:-vscode}"
RESOURCES="${DEVPOD_RESOURCES:-requests.cpu=4,requests.memory=8Gi,limits.memory=16Gi}"
DISK_SIZE="${DEVPOD_DISK_SIZE:-40Gi}"
PROVIDER="life-os-k8s"
SECRETS_FILE="$ROOT/.devpod.env"
CHART="$ROOT/helm/cpp-env"

die() {
    echo "devpod-up: $*" >&2
    exit 1
}

if [ "$NAMESPACE" = "life-os" ]; then
    die "namespace 'life-os' is production; pick another DEVPOD_NAMESPACE"
fi

need() {
    command -v "$1" >/dev/null 2>&1 || die "$1 not found in PATH"
}

ensure_secrets() {
    if [ -f "$SECRETS_FILE" ]; then
        return
    fi
    need openssl
    echo "==> generating $SECRETS_FILE (throwaway credentials of the dev env)"
    (
        umask 077
        {
            echo "DATABASE_PASSWORD=$(openssl rand -hex 24)"
            echo "REDIS_PASSWORD=$(openssl rand -hex 24)"
            echo "JWT_SECRET=$(openssl rand -hex 32)"
        } >"$SECRETS_FILE"
    )
}

secret() {
    # The file holds only KEY=<hex> lines; read one key without sourcing it.
    sed -n "s/^$1=//p" "$SECRETS_FILE" | head -1
}

deploy_env() {
    need kubectl
    need helm
    ensure_secrets
    echo "==> helm: $RELEASE in $NAMESPACE (context $CONTEXT)"
    helm dependency build "$CHART" >/dev/null
    helm upgrade --install "$RELEASE" "$CHART" \
        --kube-context "$CONTEXT" --namespace "$NAMESPACE" --create-namespace \
        -f "$CHART/values-devpod.yaml" \
        --set "credentials.dbPassword=$(secret DATABASE_PASSWORD)" \
        --set "credentials.redisPassword=$(secret REDIS_PASSWORD)" \
        --set "credentials.jwtSecret=$(secret JWT_SECRET)"
    echo "==> waiting for Postgres, Redis and Mailpit"
    local selector='app in (redis,redis-sentinel,mailpit)'
    # `kubectl wait` fails at once when nothing matches yet, so first give the
    # controllers a moment to create the pods.
    for _ in $(seq 1 30); do
        [ -n "$(kubectl --context "$CONTEXT" -n "$NAMESPACE" get pod -l "$selector" -o name)" ] && break
        sleep 5
    done
    kubectl --context "$CONTEXT" -n "$NAMESPACE" wait \
        --for=condition=Ready cluster.postgresql.cnpg.io/pg --timeout=600s
    kubectl --context "$CONTEXT" -n "$NAMESPACE" wait \
        --for=condition=Ready pod -l "$selector" --timeout=300s
}

ensure_provider() {
    need devpod
    local opts=(
        -o "KUBERNETES_CONTEXT=$CONTEXT"
        -o "KUBERNETES_NAMESPACE=$NAMESPACE"
        -o "NODE_SELECTOR=kubernetes.io/arch=arm64"
        -o "RESOURCES=$RESOURCES"
        -o "DISK_SIZE=$DISK_SIZE"
        -o "INACTIVITY_TIMEOUT=4h"
    )
    # A named instance of the kubernetes provider, so these options never leak
    # into other workspaces that use the stock `kubernetes` provider.
    if grep -q "$PROVIDER" < <(devpod provider list 2>/dev/null); then
        echo "==> devpod provider $PROVIDER: updating options"
        devpod provider set-options "$PROVIDER" "${opts[@]}"
    else
        echo "==> devpod provider $PROVIDER: adding"
        devpod provider add kubernetes --name "$PROVIDER" "${opts[@]}"
    fi
}

default_source() {
    local url branch
    url="$(git -C "$ROOT" remote get-url origin)"
    branch="$(git -C "$ROOT" rev-parse --abbrev-ref HEAD)"
    # git@github.com:o/r.git -> github.com/o/r
    url="${url#git@}"
    url="${url#https://}"
    url="${url/:/\/}"
    url="${url%.git}"
    echo "$url@$branch"
}

up_workspace() {
    ensure_provider
    local source="${DEVPOD_SOURCE:-$(default_source)}"
    echo "==> devpod up $source (workspace $WORKSPACE, provider $PROVIDER)"
    devpod up "$source" \
        --id "$WORKSPACE" \
        --provider "$PROVIDER" \
        --ide "$IDE" \
        --devcontainer-path .devcontainer/k8s/devcontainer.json \
        --workspace-env-file "$SECRETS_FILE"
}

case "${1:-up}" in
    up)
        deploy_env
        up_workspace
        ;;
    env)
        deploy_env
        ;;
    stop)
        need devpod
        devpod stop "$WORKSPACE"
        ;;
    destroy)
        need devpod
        need helm
        echo "==> deleting workspace $WORKSPACE and uninstalling $RELEASE from $NAMESPACE"
        devpod delete "$WORKSPACE" || true
        helm uninstall "$RELEASE" --kube-context "$CONTEXT" --namespace "$NAMESPACE" || true
        echo "The PVCs of the Postgres cluster and the namespace stay; remove them with"
        echo "  kubectl --context $CONTEXT delete namespace $NAMESPACE"
        ;;
    *)
        die "unknown command '$1' (up | env | stop | destroy)"
        ;;
esac
