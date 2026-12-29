# Monitoring

Namespace `monitoring`: kube-prometheus-stack 96.11.1 (release `kps`),
single-binary Tempo 3.2.2 (release `tempo`), single-binary Loki (chart 22.8.1,
release `loki`) and Alloy 1.17.0 (release `alloy`). Grafana is at
<https://grafana.tarassov.me>.

| Volume       | Size | Keeps                           |
| ------------ | ---- | ------------------------------- |
| Prometheus   | 10Gi | 10 days, capped at 8GB          |
| Tempo        | 10Gi | 7 days of traces                |
| Loki         | 10Gi | 7 days of logs                  |
| Grafana      | 1Gi  | dashboards made in the UI, users |
| Alertmanager | 1Gi  | silences                        |

All on `longhorn-single` (strict-local), pods pinned to node-1, 3 and 5.

```sh
kubectl -n monitoring create secret generic grafana-admin \
  --from-literal=admin-user=admin --from-literal=admin-password="$(openssl rand -base64 24)"
helm repo add prometheus-community https://prometheus-community.github.io/helm-charts
helm repo add grafana-community https://grafana-community.github.io/helm-charts
helm upgrade --install kps prometheus-community/kube-prometheus-stack --version 96.11.1 \
  -n monitoring -f deploy/monitoring/kube-prometheus-stack.yaml
helm upgrade --install tempo grafana-community/tempo --version 3.2.2 \
  -n monitoring -f deploy/monitoring/tempo.yaml
helm upgrade --install loki grafana-community/loki --version 22.8.1 \
  -n monitoring -f deploy/monitoring/loki.yaml
helm repo add grafana https://grafana.github.io/helm-charts
helm upgrade --install alloy grafana/alloy --version 1.17.0 \
  -n monitoring -f deploy/monitoring/alloy.yaml
# Grafana password
kubectl -n monitoring get secret grafana-admin -o jsonpath='{.data.admin-password}' | base64 -d
```

Applications send traces over OTLP to `tempo.monitoring.svc.cluster.local`,
port 4317 (gRPC) or 4318 (HTTP). Alertmanager has no receivers.

Who sends (all over HTTP, `/v1/traces`, every request sampled):

1. Life OS API, worker and Ani worker: `tracing:` in `deploy/values-prod.yaml`
   and `deploy/values-worker-prod.yaml`.
2. tarassov.me API and worker (namespace `www`): the same `tracing.enabled` and
   `tracing.otlpEndpoint` values, set on releases `api` and `worker`.
3. Traefik, so every Ingress is covered: the block below in `valuesContent` of
   the `traefik` HelmChartConfig. That object comes from
   `/var/lib/rancher/k3s/server/manifests/traefik-config.yaml` on a server
   node, so the block has to be in the file too, or k3s will drop it when it
   applies the file again.

```yaml
tracing:
  otlp:
    enabled: true
    http:
      enabled: true
      endpoint: http://tempo.monitoring.svc.cluster.local:4318/v1/traces
# Ahead of the Traefik that k3s bundles (3.7.13). Drop this block once k3s
# ships 3.8.3 or newer, or it will hold Traefik back.
image:
  registry: docker.io
  repository: library/traefik
  tag: v3.8.3
```

## Logs

Alloy runs on every node, tails `/var/log/pods` of that node and pushes to
`loki.monitoring.svc.cluster.local:3100`. Labels: `namespace`, `pod`,
`container`, `app`, `node`. In Grafana a trace links to the log lines that
carry its id, and a `tid=` or `trace_id` in a log line links back to the trace.
Loki rejects lines older than 7 days, so the first start of Alloy on a node
logs `timestamp too old` for old files once.

## Metrics and dashboards

`scrape.yaml` holds the targets that are not part of an app chart: CNPG (pods
and operator), Traefik, MinIO, Longhorn (plus a NetworkPolicy, Longhorn
refuses other pods) and a `redis_exporter` for the three Redis pods. Life OS
and tarassov.me expose `/metrics` through their charts' `serviceMonitor`
(set on releases `api` and `worker` for tarassov.me).

```sh
kubectl apply -f deploy/monitoring/scrape.yaml
deploy/monitoring/dashboards/apply.sh
```

`dashboards/build.py` regenerates the JSON from the grafana.com and MinIO
sources and from `docker/grafana/dashboards`. An edit made in the Grafana UI
is not saved back here.

