#!/usr/bin/env bash
# One ConfigMap per dashboard; Grafana's sidecar picks them up by the label.
# Server-side apply: some are too big for the client-side annotation.
set -euo pipefail
cd "$(dirname "$0")"
for f in *.json; do
  name="dashboard-${f%.json}"
  kubectl -n monitoring create configmap "$name" --from-file="$f" --dry-run=client -o yaml |
    kubectl label --local -f - grafana_dashboard=1 -o yaml |
    kubectl apply --server-side -f -
done
