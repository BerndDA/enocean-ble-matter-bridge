# metrics-stack

Prometheus scrapes the gateways' `GET /metrics` every 30 s, and Grafana shows the data in four dashboards
(folder *Gateways*): **Gateways** (all gateways: reachability, versions, Thread, heap, Matter), **EnOcean**,
**BLE sensors** and **Nuki**. Each one has a *Gateway* selector and links to the others.

```sh
docker compose up -d
```

- Prometheus: http://localhost:9090 (Status → Targets shows each gateway's scrape)
- Grafana: http://localhost:3000, no login (everyone is admin; it's a spike on the local network)
- Ports, retention (in a `.env` next to this file, which git ignores): `PROMETHEUS_PORT` (9090), `GRAFANA_PORT` (3000),
  `PROMETHEUS_RETENTION` (10y) and `PROMETHEUS_RETENTION_SIZE` (5GB); whichever is reached first deletes the
  oldest data

## Storage

About 400–500 series once all gateways have metrics (the per-device ones make up most of it). At 30 s that
is ~1.4 million samples a day; Prometheus needs ~1–2 bytes per sample, so ~2–3 MB a day or ~1 GB a year. 5 GB
lasts about five years.

## Targets

`prometheus/targets/gateways.yml` lists one global IPv6 address per gateway (`make hosts`). Prometheus reads
it again within a minute of a change, with no restart. A gateway whose firmware has no metrics yet answers
404 and shows as `up == 0`.

## Dashboards

`grafana/gen_dashboards.py` generates the JSON in `grafana/dashboards/`, and Grafana provisions it read-only.
To change a dashboard, edit the generator and run it again (`python3 grafana/gen_dashboards.py`); Grafana
reloads the files within 30 s. An edit made in the UI can only be saved as a copy.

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
