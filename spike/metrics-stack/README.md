# metrics-stack

Prometheus scrapes the gateways' `GET /metrics` every 30 s, and Grafana shows the data.
There are no dashboards yet: open Explore and pick a metric.

```sh
docker compose up -d
```

- Prometheus: http://localhost:9090 (Status → Targets shows each gateway's scrape)
- Grafana: http://localhost:3000, user `admin`, password `admin` unless `GRAFANA_ADMIN_PASSWORD` is set (in a
  `.env` next to this file, which git ignores)
- Ports, retention: `PROMETHEUS_PORT` (9090), `GRAFANA_PORT` (3000), `PROMETHEUS_RETENTION` (90d)

## Targets

`prometheus/targets/gateways.yml` lists one global IPv6 address per gateway (`make hosts`). Prometheus reads
it again within a minute of a change, with no restart. A gateway whose firmware has no metrics yet answers
404 and shows as `up == 0`.

## Networking

The gateways only have IPv6 addresses on the Thread network, which a host reaches through the border
router. So both services use host networking, which needs a Docker host with that IPv6 route:

- **Pi (smbserv)**: has the route; the stack works as is.
- **Colima on the Mac** (vz): needs `network.address: true` in the profile's `colima.yaml` (or
  `colima start --network-address`). The VM then gets a second interface (`col0`) on macOS's shared network,
  with an IPv6 default route that macOS translates to the LAN, so the gateways are reachable. No sudo is
  needed. Without it, the VM has only link-local IPv6 and every gateway fails with "no route".

## Later: Mimir

To keep the data in Mimir, add a `remote_write` section to `prometheus/prometheus.yml` with Mimir's push
URL, or replace Prometheus with Grafana Alloy using the same scrape targets.
