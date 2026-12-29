# Shared Redis

Redis with Sentinel in namespace `redis`, chart
[DandyDeveloper redis-ha](https://github.com/DandyDeveloper/charts/tree/master/charts/redis-ha)
4.53.0. Three pods, each with a server and a Sentinel, quorum 2, no volumes.

| Client       | Logical db |
| ------------ | ---------- |
| tarassov.me  | 0          |
| life-os      | 3          |

```sh
kubectl create namespace redis
# One password for Redis and Sentinel, the same the clients have.
kubectl -n redis create secret generic redis-auth --from-literal=auth='<password>'
helm repo add dandydev https://dandydeveloper.github.io/charts
helm upgrade --install redis dandydev/redis-ha --version 4.53.0 -n redis -f deploy/redis/values.yaml
```

Clients connect through Sentinel, master group `mymaster`, nodes
`redis-redis-ha-announce-{0,1,2}.redis.svc.cluster.local:26379`.

The official Valkey chart (valkey-helm) was tried and
dropped: its Sentinel accepts only the ACL user `sentinel`, and the clients
send a password without a user name.

Current master:

```sh
kubectl -n redis exec redis-redis-ha-server-0 -c redis -- \
  sh -c 'REDISCLI_AUTH="$AUTH" redis-cli -p 26379 sentinel get-master-addr-by-name mymaster'
```
