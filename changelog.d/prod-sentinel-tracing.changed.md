Production values: the API and worker reach the shared Redis in namespace `redis` through Sentinel, send traces to Tempo and publish ServiceMonitors; the API NetworkPolicy allows that egress.
