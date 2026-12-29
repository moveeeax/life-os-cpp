#!/usr/bin/env python3
"""Writes the dashboard JSON next to this file.

Usage: python3 -I build.py <dir with the downloaded community JSON>
Sources: grafana.com 20417 (CNPG), 763 (Redis), 17346 (Traefik), 16888
(Longhorn) as <id>.json; minio/minio docs/metrics/prometheus/grafana as
minio.json and minio-bucket.json. The app dashboards come from
docker/grafana/dashboards.
"""

import copy
import json
import pathlib
import re
import sys

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parents[2]
SOURCE = pathlib.Path(sys.argv[1])
PROM = {"type": "prometheus", "uid": "prometheus"}


def write(name, board):
    board.pop("id", None)
    (HERE / f"{name}.json").write_text(json.dumps(board, separators=(",", ":")) + "\n")


def community(source, name, title):
    text = (SOURCE / f"{source}.json").read_text()
    board = json.loads(text)
    inputs = {i["name"]: i for i in board.pop("__inputs", [])}
    for key, value in inputs.items():
        uid = "__expr__" if key == "DS_EXPRESSION" else "prometheus"
        text = text.replace("${%s}" % key, uid)
    board = json.loads(text)
    board.pop("__inputs", None)
    board.pop("__requires", None)
    for var in board.get("templating", {}).get("list", []):
        if var.get("type") == "datasource":
            var["current"] = {"text": "Prometheus", "value": "prometheus"}
    board["title"] = title
    write(name, board)


def app(name, title, api_job, worker_job, namespace):
    panels, variables, bottom, next_id = [], {}, 0, 1
    for kind in ("cpp-api", "cpp-worker"):
        board = json.loads((REPO / f"docker/grafana/dashboards/{kind}/{kind}.json").read_text())
        for var in board.get("templating", {}).get("list", []):
            variables[var["name"]] = var
        height = 0
        for panel in copy.deepcopy(board["panels"]):
            height = max(height, panel["gridPos"]["y"] + panel["gridPos"]["h"])
            panel["gridPos"]["y"] += bottom
            panel["id"], next_id = next_id, next_id + 1
            panel["datasource"] = PROM
            for target in panel.get("targets", []):
                target["datasource"] = PROM
                expr = target.get("expr", "")
                expr = expr.replace('job="life_os_cpp_worker"', f'job=~"{worker_job}"')
                expr = expr.replace('job="life_os_cpp"', f'job="{api_job}"')
                # Both API replicas report the same queue depth.
                expr = re.sub(r"(jobs_dlq_depth\{[^}]*)\}", rf'\1, job="{api_job}"}}', expr)
                expr = expr.replace("sum(jobs_dlq_depth", "sum(max by (type) (jobs_dlq_depth").replace(
                    f'job="{api_job}"}})', f'job="{api_job}"}}))'
                ) if expr.startswith("sum(jobs_dlq_depth") else expr
                if kind == "cpp-worker":
                    for metric in ("retries_total", "worker_active_jobs", "jobs_processed_total"):
                        expr = re.sub(rf"\b{metric}\b(?!\{{)", f'{metric}{{job=~"{worker_job}"}}', expr)
                    expr = re.sub(
                        r"\bjob_processing_duration_seconds_bucket\b",
                        f'job_processing_duration_seconds_bucket{{job=~"{worker_job}"}}',
                        expr,
                    )
                # No 5xx yet means no series; show 0 instead of an empty panel.
                expr = re.sub(r'sum\(rate\(http_requests_total\{[^}]*status=~"5\.\."\}\[5m\]\)\)', r"(\g<0> or vector(0))", expr)
                if "expr" in target:
                    target["expr"] = expr
            panels.append(panel)
        bottom += height
    selector = '{namespace="%s"}' % namespace
    for title_, expr, h in (
        ("Error and warning lines", selector + ' |~ `"level":"(error|warning|warn|critical)"`', 10),
        ("All logs", selector, 12),
    ):
        loki = {"type": "loki", "uid": "loki"}
        panels.append(
            {
                "id": next_id,
                "type": "logs",
                "title": title_,
                "datasource": loki,
                "gridPos": {"x": 0, "y": bottom, "w": 24, "h": h},
                "targets": [{"refId": "A", "datasource": loki, "expr": expr}],
                "options": {"showTime": True, "wrapLogMessage": True, "enableLogDetails": True},
            }
        )
        next_id, bottom = next_id + 1, bottom + h
    write(
        name,
        {
            "uid": name,
            "title": title,
            "schemaVersion": 39,
            "refresh": "30s",
            "time": {"from": "now-3h", "to": "now"},
            "templating": {"list": list(variables.values())},
            "panels": panels,
        },
    )


community("20417", "postgres", "PostgreSQL (CloudNativePG)")
# One upstream tile shows CPU, memory and connections and reuses the storage
# wording: 98% of the memory *request* reads as "Data Loss". Rename that step.
board = json.loads((HERE / "postgres.json").read_text())
stack = list(board["panels"])
while stack:
    panel = stack.pop()
    stack += panel.get("panels", [])
    if len(panel.get("targets", [])) == 3 and panel.get("type") == "stat":
        for mapping in panel["fieldConfig"]["defaults"].get("mappings", []):
            for option in mapping.get("options", {}).values():
                if isinstance(option, dict) and option.get("text") == "Data Loss":
                    option["text"] = "Over request"
write("postgres", board)
community("763", "redis", "Redis")
community("17346", "traefik", "Traefik")
# The upstream board cuts service names to two words, which folds several
# services into one series; keep the whole name, without the provider suffix.
board = HERE / "traefik.json"
board.write_text(board.read_text().replace("([^-]+-[^-]+).*", "(.*)@.*"))
community("16888", "longhorn", "Longhorn")
community("minio", "minio", "MinIO")
community("minio-bucket", "minio-bucket", "MinIO buckets")
app("life-os", "Life OS", "life-os-cpp", "life-os-cpp-worker|life-os-ani-worker", "life-os")
app("tarassov-me", "tarassov.me", "api-tarassov-me", "worker-tarassov-me-worker", "www")
