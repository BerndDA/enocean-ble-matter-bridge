#!/usr/bin/env python3
"""
Generates the Grafana dashboards in grafana/dashboards/ (provisioned read-only; edit this file, not the
JSON, then run it again):

  python3 grafana/gen_dashboards.py

Grafana picks up the changed files within 30 s.
"""

import json
from pathlib import Path

OUT = Path(__file__).parent / "dashboards"
DS = {"type": "prometheus", "uid": "prometheus"}

# --- helpers -----------------------------------------------------------------------------------


class Layout:
    """Places panels left to right in rows of 24 grid units."""

    def __init__(self):
        self.x = 0
        self.y = 0
        self.row_h = 0

    def place(self, w, h):
        if self.x + w > 24:
            self.newline()
        pos = {"x": self.x, "y": self.y, "w": w, "h": h}
        self.x += w
        self.row_h = max(self.row_h, h)
        return pos

    def newline(self):
        if self.x:
            self.y += self.row_h
        self.x = 0
        self.row_h = 0


def q(expr, legend="", instant=False, table=False, ref=None):
    t = {"datasource": DS, "expr": expr, "legendFormat": legend or "__auto", "refId": ref or "A"}
    if instant:
        t["instant"] = True
        t["range"] = False
    if table:
        t["format"] = "table"
    return t


def refs(targets):
    for i, t in enumerate(targets):
        t["refId"] = chr(ord("A") + i)
    return targets


def mapping(values):
    """{value: (text, color)} -> a Grafana value mapping."""
    return [
        {
            "type": "value",
            "options": {
                str(k): {"text": text, "color": color, "index": i} for i, (k, (text, color)) in enumerate(values.items())
            },
        }
    ]


ON_OFF = mapping({0: ("off", "text"), 1: ("on", "yellow")})
YES_NO = mapping({0: ("no", "text"), 1: ("yes", "orange")})
UP_DOWN = mapping({0: ("down", "red"), 1: ("up", "green")})
OK_FAIL = mapping({0: ("no", "red"), 1: ("yes", "green")})

NUKI_LOCK = mapping(
    {
        0: ("uncalibrated", "orange"),
        1: ("locked", "green"),
        2: ("unlocking", "blue"),
        3: ("unlocked", "yellow"),
        4: ("locking", "blue"),
        5: ("unlatched", "orange"),
        6: ("unlocked (lock 'n' go)", "yellow"),
        7: ("unlatching", "blue"),
        252: ("calibration", "purple"),
        253: ("boot run", "purple"),
        254: ("motor blocked", "red"),
        255: ("undefined", "red"),
    }
)
NUKI_DOOR = mapping(
    {
        0: ("no door sensor", "text"),
        1: ("sensor deactivated", "text"),
        2: ("closed", "green"),
        3: ("open", "orange"),
        4: ("unknown", "purple"),
        5: ("calibrating", "purple"),
        16: ("uncalibrated", "purple"),
        240: ("tampered", "red"),
        255: ("not reported", "text"),
    }
)
MATTER_LOCK = mapping(
    {0: ("not fully locked", "orange"), 1: ("locked", "green"), 2: ("unlocked", "yellow"), 3: ("unlatched", "orange")}
)
EQ3_MODE = mapping({0: ("auto", "green"), 1: ("manual", "blue"), 2: ("holiday", "purple")})


def panel(kind, title, targets, pos, unit=None, mappings=None, decimals=None, min=None, max=None, options=None,
          custom=None, overrides=None, transformations=None, thresholds=None, description=None):
    defaults = {"custom": custom or {}}
    if unit:
        defaults["unit"] = unit
    if mappings:
        defaults["mappings"] = mappings
        # The mappings bring their own colors. With "thresholds", a state timeline that merges equal values
        # groups them by threshold and never applies the mappings.
        defaults["color"] = {"mode": "fixed", "fixedColor": "text"} if kind == "state-timeline" else {"mode": "thresholds"}
    if decimals is not None:
        defaults["decimals"] = decimals
    if min is not None:
        defaults["min"] = min
    if max is not None:
        defaults["max"] = max
    if kind != "state-timeline":
        defaults["thresholds"] = thresholds or {"mode": "absolute", "steps": [{"color": "text", "value": None}]}
    if kind == "timeseries" and not mappings:
        defaults["color"] = {"mode": "palette-classic"}
    p = {
        "type": kind,
        "title": title,
        "datasource": DS,
        "gridPos": pos,
        "targets": refs(targets),
        "fieldConfig": {"defaults": defaults, "overrides": overrides or []},
        "options": options or {},
    }
    if transformations:
        p["transformations"] = transformations
    if description:
        p["description"] = description
    return p


def timeseries(title, targets, pos, unit=None, stack=False, bars=False, **kw):
    custom = {"lineWidth": 2, "fillOpacity": 10, "showPoints": "never", "spanNulls": 120000}
    if bars:
        custom.update({"drawStyle": "bars", "fillOpacity": 60, "lineWidth": 1})
    if stack:
        custom["stacking"] = {"mode": "normal"}
    options = {"legend": {"displayMode": "list", "placement": "bottom"}, "tooltip": {"mode": "multi", "sort": "desc"}}
    p = panel("timeseries", title, targets, pos, unit=unit, custom=custom, options=options, **kw)
    if bars:
        # Bars count increase(...[$__interval]) per bar. With the 30 s scrape interval, a window shorter
        # than about a minute rarely holds the two samples increase() needs and comes out empty, so each
        # bar covers at least 5 minutes.
        p["interval"] = "5m"
    return p


def stat(title, targets, pos, unit=None, text_mode="auto", color_mode="value", graph=False, **kw):
    options = {
        "reduceOptions": {"calcs": ["lastNotNull"], "fields": "", "values": False},
        "textMode": text_mode,
        "colorMode": color_mode,
        "graphMode": "area" if graph else "none",
        "justifyMode": "auto",
        "orientation": "auto",
    }
    return panel("stat", title, targets, pos, unit=unit, options=options, **kw)


def gauge(title, targets, pos, unit=None, min=0, max=100, steps=None, **kw):
    """A dial per series, for a single value on a fixed scale. @p steps: [(from, color), ...], lowest first."""
    options = {
        "reduceOptions": {"calcs": ["lastNotNull"], "fields": "", "values": False},
        "orientation": "auto",
        "showThresholdLabels": False,
        "showThresholdMarkers": True,
        "minVizWidth": 75,
        "minVizHeight": 75,
    }
    thresholds = None
    if steps:
        thresholds = {"mode": "absolute",
                      "steps": [{"color": color, "value": None if i == 0 else value}
                                for i, (value, color) in enumerate(steps)]}
    p = panel("gauge", title, targets, pos, unit=unit, min=min, max=max, options=options, thresholds=thresholds, **kw)
    p["fieldConfig"]["defaults"]["color"] = {"mode": "thresholds"}
    return p


BATTERY_STEPS = [(0, "red"), (20, "orange"), (40, "green")]
RSSI_STEPS = [(-100, "red"), (-85, "orange"), (-75, "green")]


def timeline(title, targets, pos, mappings, **kw):
    options = {
        "mergeValues": True,
        "showValue": "auto",
        "alignValue": "left",
        "rowHeight": 0.85,
        "legend": {"showLegend": False},
        "tooltip": {"mode": "single"},
    }
    custom = {"fillOpacity": 75, "lineWidth": 0}
    return panel("state-timeline", title, targets, pos, mappings=mappings, options=options, custom=custom, **kw)


def table(title, targets, pos, hide=(), rename=None, order=None, overrides=None, sort=None, **kw):
    """Instant queries with identical label sets, merged into one row per series."""
    for t in targets:
        # "+ 0" drops the metric name; with it, each query's rows differ in __name__ and the merge can't join
        # them into one row per series.
        t.update({"expr": f"({t['expr']}) + 0", "instant": True, "range": False, "format": "table"})
    excluded = {name: True for name in ("Time", "job", "node", "__name__", *hide)}
    transformations = [
        {"id": "merge", "options": {}},
        {
            "id": "organize",
            "options": {
                "excludeByName": excluded,
                "renameByName": rename or {},
                "indexByName": {name: i for i, name in enumerate(order or [])},
            },
        },
    ]
    options = {"showHeader": True, "cellHeight": "sm", "footer": {"show": False}}
    if sort:
        options["sortBy"] = [{"displayName": sort, "desc": False}]
    return panel("table", title, targets, pos, options=options, overrides=overrides, transformations=transformations,
                 custom={"align": "auto", "cellOptions": {"type": "auto"}}, **kw)


def column(name, unit=None, mappings=None, decimals=None, cell=None, width=None):
    """Field override for one table column."""
    props = []
    if unit:
        props.append({"id": "unit", "value": unit})
    if decimals is not None:
        props.append({"id": "decimals", "value": decimals})
    if mappings:
        props.append({"id": "mappings", "value": mappings})
    if cell:
        props.append({"id": "custom.cellOptions", "value": {"type": cell}})
    if width:
        props.append({"id": "custom.width", "value": width})
    return {"matcher": {"id": "byName", "options": name}, "properties": props}


def row(title, pos):
    return {"type": "row", "title": title, "collapsed": False, "gridPos": pos, "panels": []}


def dashboard(uid, title, panels, var_metric, description, links_tag="gateways"):
    return {
        "uid": uid,
        "title": title,
        "description": description,
        "tags": [links_tag],
        "timezone": "browser",
        "editable": False,
        "graphTooltip": 1,
        "refresh": "30s",
        "time": {"from": "now-6h", "to": "now"},
        "schemaVersion": 39,
        "version": 1,
        "links": [
            {"type": "dashboards", "tags": [links_tag], "asDropdown": False, "title": "Gateways", "includeVars": False,
             "keepTime": True}
        ],
        "templating": {
            "list": [
                {
                    "name": "instance",
                    "label": "Gateway",
                    "type": "query",
                    "datasource": DS,
                    "query": {"query": f"label_values({var_metric}, instance)", "refId": "instance"},
                    "definition": f"label_values({var_metric}, instance)",
                    "refresh": 2,
                    "multi": True,
                    "includeAll": True,
                    "current": {"selected": True, "text": ["All"], "value": ["$__all"]},
                    "sort": 1,
                }
            ]
        },
        "panels": panels,
    }


I = 'instance=~"$instance"'
DBM = "dBm"  # custom unit: Grafana shows unknown units as a suffix

# --- Gateways (overview) -------------------------------------------------------------------------


def overview():
    L = Layout()
    p = []
    p.append(
        table(
            "Gateways",
            [
                q(f"gateway_uptime_seconds{{{I}}}"
                  f" * on(instance) group_left(app, version, board, boot_reason) gateway_info"
                  f" * on(instance) group_left(role, network, channel) gateway_thread_info"),
                q(f"gateway_boots_total{{{I}}}"
                  f" * on(instance) group_left(app, version, board, boot_reason) gateway_info"
                  f" * on(instance) group_left(role, network, channel) gateway_thread_info"),
                q(f"gateway_matter_subscriptions{{{I}}}"
                  f" * on(instance) group_left(app, version, board, boot_reason) gateway_info"
                  f" * on(instance) group_left(role, network, channel) gateway_thread_info"),
            ],
            L.place(24, 6),
            hide=("network",),
            rename={"Value #A": "Uptime", "Value #B": "Boots", "Value #C": "Matter subscriptions",
                    "boot_reason": "Last boot", "role": "Thread role", "channel": "Thread channel", "instance": "Gateway"},
            order=["instance", "app", "version", "board", "role", "channel", "Value #A", "boot_reason", "Value #B",
                   "Value #C"],
            overrides=[column("Uptime", unit="s", decimals=0)],
        )
    )
    p.append(
        timeline(
            "Reachable (scrape succeeded)",
            [q(f'up{{job="gateways", {I}}}', "{{instance}}")],
            L.place(24, 5),
            UP_DOWN,
            description="0 also while a gateway's firmware has no /metrics yet (404).",
        )
    )
    L.newline()
    p.append(row("Thread", L.place(24, 1)))
    # A child has a parent, a router only neighbors: the parent's RSSI if there is one, else the strongest
    # neighbor's (`or` takes the second only for gateways without the first).
    p.append(timeseries("Thread link RSSI",
                        [q(f"gateway_thread_parent_rssi_dbm{{{I}}} or gateway_thread_best_neighbor_rssi_dbm{{{I}}}",
                           "{{instance}}")],
                        L.place(12, 8), unit=DBM,
                        description="As a child: the parent. As a router: the strongest neighbor."))
    p.append(timeseries("Neighbors", [q(f"gateway_thread_neighbors{{{I}}}", "{{instance}}")], L.place(12, 8),
                        decimals=0, min=0))
    p.append(timeseries("Scrape duration (round trip over Thread)",
                        [q(f'scrape_duration_seconds{{job="gateways", {I}}}', "{{instance}}")], L.place(12, 8),
                        unit="s"))
    p.append(timeline("Thread role", [q(f"gateway_thread_info{{{I}}}", "{{instance}}: {{role}}")], L.place(12, 8),
                      mapping({1: ("", "green")}),
                      description="One row per gateway and role it had in the time range."))
    L.newline()
    p.append(row("System and Matter", L.place(24, 1)))
    # gateway_heap_high_watermark_bytes is 0 on these boards, so no panel for it
    p.append(timeseries("Heap free", [q(f"gateway_heap_free_bytes{{{I}}}", "{{instance}}")], L.place(12, 8),
                        unit="bytes"))
    p.append(timeseries("Matter subscriptions", [q(f"gateway_matter_subscriptions{{{I}}}", "{{instance}}")],
                        L.place(12, 8), decimals=0, min=0))
    p.append(timeseries("Uptime", [q(f"gateway_uptime_seconds{{{I}}}", "{{instance}}")], L.place(12, 8), unit="s",
                        description="Drops to 0 at a restart."))
    p.append(timeline("Commissioning window open", [q(f"gateway_matter_commissioning_open{{{I}}}", "{{instance}}")],
                      L.place(12, 8), YES_NO))
    return dashboard("gateways-overview", "Gateways", p, "gateway_info",
                     "All gateways: reachability, versions, Thread links, heap and Matter.")


# --- EnOcean ---------------------------------------------------------------------------------------


def enocean():
    L = Layout()
    p = []
    dev = lambda m: f"{m}{{{I}}} * on(instance, endpoint) group_left(kind, type, lamp) enocean_device_info"  # noqa: E731

    p.append(stat("TCM", [q(f"enocean_tcm_up{{{I}}}", "{{instance}}")], L.place(4, 4), mappings=OK_FAIL,
                  color_mode="background"))
    p.append(stat("TCM base ID / firmware", [q(f"enocean_tcm_info{{{I}}}", "{{base_id}} / {{app_version}}")],
                  L.place(5, 4), text_mode="name"))
    p.append(stat("Received / min", [q(f"sum(rate(enocean_tcm_received_telegrams_total{{{I}}}[$__rate_interval])) * 60")],
                  L.place(3, 4), decimals=1, graph=True))
    p.append(stat("Sent / min", [q(f"sum(rate(enocean_tcm_sent_telegrams_total{{{I}}}[$__rate_interval])) * 60")],
                  L.place(3, 4), decimals=1, graph=True))
    p.append(stat("Errors in range",
                  [q(f"sum(increase(enocean_tcm_crc_errors_total{{{I}}}[$__range]))"
                     f" + sum(increase(enocean_tcm_rx_overruns_total{{{I}}}[$__range]))"
                     f" + sum(increase(enocean_tcm_send_errors_total{{{I}}}[$__range]))")],
                  L.place(3, 4), decimals=0,
                  thresholds={"mode": "absolute", "steps": [{"color": "green", "value": None}, {"color": "red", "value": 1}]},
                  description="CRC errors, receive overruns and send errors together."))
    p.append(stat("Senders heard", [q(f"sum(enocean_seen_senders{{{I}}})")], L.place(3, 4), decimals=0))
    p.append(stat("Bridged devices", [q(f"count(enocean_device_info{{{I}}}) or vector(0)")], L.place(3, 4),
                  decimals=0))
    L.newline()
    p.append(
        table(
            "Devices",
            [
                q(dev("enocean_device_on")),
                q(dev("enocean_device_power_watts")),
                q(dev("enocean_device_rssi_dbm")),
                q(dev("enocean_device_last_seen_age_seconds")),
                q(dev("enocean_device_telegrams_total")),
                q(dev("enocean_device_stepping")),
            ],
            L.place(24, 11),  # 8 devices plus header without scrolling
            rename={"Value #A": "State", "Value #B": "Power", "Value #C": "RSSI", "Value #D": "Last heard",
                    "Value #E": "Telegrams", "Value #F": "Stepping", "instance": "Gateway", "name": "Device",
                    "id": "ID", "endpoint": "Endpoint", "kind": "Kind", "type": "Type", "lamp": "Lamp"},
            order=["name", "Value #A", "Value #B", "Value #C", "Value #D", "Value #E", "Value #F", "id", "endpoint",
                   "kind", "type", "lamp", "instance"],
            overrides=[
                column("State", mappings=ON_OFF, cell="color-text"),
                column("Power", unit="watt"),
                column("RSSI", unit=DBM),
                column("Last heard", unit="s"),
                column("Stepping", mappings=YES_NO),
            ],
            sort="Device",
        )
    )
    p.append(timeline("On / off", [q(f"enocean_device_on{{{I}}}", "{{name}}")], L.place(24, 9), ON_OFF))
    p.append(timeseries("Power", [q(f"enocean_device_power_watts{{{I}}}", "{{name}}")], L.place(12, 8), unit="watt"))
    p.append(timeseries("RSSI per device", [q(f"enocean_device_rssi_dbm{{{I}}}", "{{name}}")], L.place(12, 8),
                        unit=DBM))
    p.append(timeseries("Telegrams per device",
                        [q(f"increase(enocean_device_telegrams_total{{{I}}}[$__interval])", "{{name}}")],
                        L.place(12, 8), bars=True, stack=True, decimals=0))
    p.append(timeseries("Last heard", [q(f"enocean_device_last_seen_age_seconds{{{I}}}", "{{name}}")], L.place(12, 8),
                        unit="s"))
    L.newline()
    p.append(row("TCM", L.place(24, 1)))
    p.append(timeseries("Telegrams / min",
                        [q(f"rate(enocean_tcm_received_telegrams_total{{{I}}}[$__rate_interval]) * 60",
                           "{{instance}} received"),
                         q(f"rate(enocean_tcm_sent_telegrams_total{{{I}}}[$__rate_interval]) * 60", "{{instance}} sent")],
                        L.place(12, 8), decimals=1))
    p.append(timeseries("Errors",
                        [q(f"increase(enocean_tcm_crc_errors_total{{{I}}}[$__interval])", "{{instance}} CRC {{part}}"),
                         q(f"increase(enocean_tcm_rx_overruns_total{{{I}}}[$__interval])", "{{instance}} RX overrun"),
                         q(f"increase(enocean_tcm_send_errors_total{{{I}}}[$__interval])", "{{instance}} send error")],
                        L.place(12, 8), bars=True, stack=True, decimals=0))
    return dashboard("gateways-enocean", "EnOcean", p, "enocean_tcm_info",
                     "EnOcean gateways: TCM, bridged actuators and their telegrams.")


# --- BLE --------------------------------------------------------------------------------------------


def ble():
    L = Layout()
    p = []
    thermo = lambda m: f"{m}{{{I}}} and on(instance, address) ble_thermostat_target_celsius"  # noqa: E731

    p.append(stat("Devices heard", [q(f"sum(ble_devices_seen{{{I}}})")], L.place(4, 4), decimals=0))
    p.append(stat("Bridged sensors", [q(f"count(ble_sensor_info{{{I}}}) or vector(0)")], L.place(4, 4), decimals=0))
    p.append(stat("Unreachable", [q(f"count(ble_sensor_reachable{{{I}}} == 0) or vector(0)")], L.place(4, 4),
                  decimals=0,
                  thresholds={"mode": "absolute", "steps": [{"color": "green", "value": None}, {"color": "red", "value": 1}]},
                  color_mode="background"))
    p.append(stat("Scan", [q(f"ble_scan_running{{{I}}}", "{{instance}}")], L.place(4, 4),
                  mappings=mapping({0: ("stopped", "red"), 1: ("running", "green")}), color_mode="background"))
    p.append(stat("Scan mode", [q(f"ble_scan_active{{{I}}}", "{{instance}}")], L.place(4, 4),
                  mappings=mapping({0: ("passive", "text"), 1: ("active", "blue")})))
    p.append(gauge("Lowest battery", [q(f"min(ble_device_battery_percent{{{I}}})")], L.place(4, 4), unit="percent",
                   steps=BATTERY_STEPS))
    L.newline()
    p.append(gauge("Sensor battery", [q(f"ble_device_battery_percent{{{I}}}", "{{name}}")], L.place(12, 6),
                   unit="percent", steps=BATTERY_STEPS))
    # eQ-3 thermostats send no percentage, only the voltage of their 2 AA cells (and a battery-low flag)
    p.append(gauge("Thermostat battery", [q(thermo("ble_device_battery_volts"), "{{name}}")], L.place(12, 6),
                   unit="volt", min=2.0, max=3.2, decimals=2, steps=[(0, "red"), (2.4, "orange"), (2.6, "green")],
                   description="2 AA cells. Red below 2.4 V, where eq3-custom-fw 2.02 (like eQ-3's own firmware) "
                               "raises its low-battery flag; orange from 2.6 V down as an early hint."))
    p.append(
        table(
            "Devices heard",
            [
                q(f"ble_device_temperature_celsius{{{I}}}"),
                q(f"ble_device_humidity_percent{{{I}}}"),
                q(f"ble_device_battery_percent{{{I}}}"),
                q(f"ble_device_battery_volts{{{I}}}"),
                q(f"ble_device_rssi_dbm{{{I}}}"),
                q(f"ble_device_last_seen_age_seconds{{{I}}}"),
                q(f"ble_device_max_gap_seconds{{{I}}}"),
            ],
            L.place(24, 11),  # 8 devices plus header without scrolling
            rename={"Value #A": "Temperature", "Value #B": "Humidity", "Value #C": "Battery", "Value #D": "Voltage",
                    "Value #E": "RSSI", "Value #F": "Last heard", "Value #G": "Longest gap", "instance": "Gateway",
                    "name": "Device", "address": "Address"},
            order=["name", "Value #A", "Value #B", "Value #C", "Value #D", "Value #E", "Value #F", "Value #G",
                   "address", "instance"],
            overrides=[
                column("Temperature", unit="celsius", decimals=1),
                column("Humidity", unit="humidity", decimals=0),
                column("Battery", unit="percent", cell="color-text"),
                column("Voltage", unit="volt", decimals=2),
                column("RSSI", unit=DBM),
                column("Last heard", unit="s"),
                column("Longest gap", unit="s"),
            ],
            sort="Device",
            description="Every BTHome device the gateway hears; bridged ones show their Matter name.",
        )
    )
    p.append(timeseries("Temperature", [q(f"ble_device_temperature_celsius{{{I}}}", "{{name}}")], L.place(12, 9),
                        unit="celsius", decimals=1))
    p.append(timeseries("Humidity", [q(f"ble_device_humidity_percent{{{I}}}", "{{name}}")], L.place(12, 9),
                        unit="humidity", decimals=0))
    p.append(timeseries("Battery", [q(f"ble_device_battery_percent{{{I}}}", "{{name}}")], L.place(8, 8),
                        unit="percent", min=0, max=100))
    p.append(timeseries("Battery voltage", [q(f"ble_device_battery_volts{{{I}}}", "{{name}}")], L.place(8, 8),
                        unit="volt", decimals=2))
    p.append(timeseries("RSSI", [q(f"ble_device_rssi_dbm{{{I}}}", "{{name}}")], L.place(8, 8), unit=DBM))
    p.append(timeseries("Measurements",
                        [q(f"increase(ble_device_measurements_total{{{I}}}[$__interval])", "{{name}}")],
                        L.place(8, 8), bars=True, stack=True, decimals=0,
                        description="New measurements (distinct packet IDs); repeated advertisements count once."))
    p.append(timeseries("Longest gap since boot", [q(f"ble_device_max_gap_seconds{{{I}}}", "{{name}}")],
                        L.place(8, 8), unit="s"))
    p.append(timeline("Bridged sensor reachable", [q(f"ble_sensor_reachable{{{I}}}", "{{name}}")], L.place(8, 8),
                      OK_FAIL))
    L.newline()
    p.append(row("Thermostats (eQ-3)", L.place(24, 1)))
    p.append(timeseries("Room and target temperature",
                        [q(thermo("ble_device_temperature_celsius"), "{{name}} room"),
                         q(f"ble_thermostat_target_celsius{{{I}}}", "{{name}} target")],
                        L.place(12, 9), unit="celsius", decimals=1,
                        overrides=[{"matcher": {"id": "byRegexp", "options": ".* target"},
                                    "properties": [{"id": "custom.lineStyle",
                                                    "value": {"fill": "dash", "dash": [10, 10]}},
                                                   {"id": "custom.fillOpacity", "value": 0}]}]))
    p.append(timeseries("Valve opening", [q(f"ble_thermostat_valve_percent{{{I}}}", "{{name}}")], L.place(12, 9),
                        unit="percent", min=0, max=100))
    p.append(timeline("Mode", [q(f"ble_thermostat_mode{{{I}}}", "{{name}}")], L.place(12, 7), EQ3_MODE))
    p.append(timeline("Window open", [q(f"ble_thermostat_window_open{{{I}}}", "{{name}}")], L.place(12, 7),
                      mapping({0: ("closed", "text"), 1: ("open", "blue")})))
    p.append(timeline("Boost", [q(f"ble_thermostat_boost{{{I}}}", "{{name}}")], L.place(8, 7),
                      mapping({0: ("off", "text"), 1: ("boost", "red")})))
    p.append(timeline("Battery low", [q(f"ble_thermostat_battery_low{{{I}}}", "{{name}}")], L.place(8, 7),
                      mapping({0: ("ok", "green"), 1: ("low", "red")})))
    p.append(timeline("Connected to the gateway", [q(f"ble_thermostat_connected{{{I}}}", "{{name}}")], L.place(8, 7),
                      YES_NO))
    return dashboard("gateways-ble", "BLE sensors", p, "ble_scan_running",
                     "BLE gateways: BTHome sensors and eQ-3 thermostats.")


# --- Nuki -------------------------------------------------------------------------------------------


def nuki():
    L = Layout()
    p = []
    p.append(stat("Lock", [q(f"nuki_lock_state{{{I}}}", "{{instance}}")], L.place(4, 5), mappings=NUKI_LOCK,
                  color_mode="background"))
    p.append(stat("Door", [q(f"nuki_door_state{{{I}}}", "{{instance}}")], L.place(4, 5), mappings=NUKI_DOOR,
                  color_mode="background"))
    p.append(gauge("Battery", [q(f"nuki_battery_percent{{{I}}}", "{{instance}}")], L.place(3, 5), unit="percent",
                   steps=BATTERY_STEPS))
    p.append(stat("Battery critical", [q(f"nuki_battery_critical{{{I}}}", "{{instance}}")], L.place(3, 5),
                  mappings=mapping({0: ("no", "green"), 1: ("yes", "red")}), color_mode="background"))
    p.append(stat("Charging", [q(f"nuki_battery_charging{{{I}}}", "{{instance}}")], L.place(2, 5), mappings=YES_NO))
    p.append(gauge("RSSI", [q(f"nuki_rssi_dbm{{{I}}}", "{{instance}}")], L.place(3, 5), unit=DBM, min=-100, max=-30,
                   steps=RSSI_STEPS))
    p.append(stat("Nuki", [q(f"nuki_info{{{I}}}", "{{name}} {{firmware}} (hw {{hardware}})")], L.place(5, 5),
                  text_mode="name"))
    L.newline()
    p.append(timeline("Lock (Nuki)", [q(f"nuki_lock_state{{{I}}}", "{{instance}}")], L.place(24, 4), NUKI_LOCK))
    p.append(timeline("Door sensor", [q(f"nuki_door_state{{{I}}}", "{{instance}}")], L.place(24, 4), NUKI_DOOR))
    p.append(timeline("Matter endpoints", [q(f"nuki_endpoint_lock_state{{{I}}}", "{{name}}")], L.place(24, 5),
                      MATTER_LOCK, description="The lock state the gateway reports to Matter, per endpoint."))
    p.append(timeline("Matter endpoints reachable", [q(f"nuki_endpoint_reachable{{{I}}}", "{{name}}")],
                      L.place(24, 5), OK_FAIL))
    p.append(timeseries("Battery", [q(f"nuki_battery_percent{{{I}}}", "{{instance}}")], L.place(12, 8),
                        unit="percent", min=0, max=100))
    p.append(timeseries("RSSI", [q(f"nuki_rssi_dbm{{{I}}}", "{{instance}}")], L.place(12, 8), unit=DBM))
    L.newline()
    p.append(row("Bluetooth", L.place(24, 1)))
    p.append(timeseries("Requests",
                        [q(f"increase(nuki_requests_total{{{I}}}[$__interval])", "requests"),
                         q(f"increase(nuki_request_failures_total{{{I}}}[$__interval])", "failed")],
                        L.place(8, 8), bars=True, decimals=0,
                        overrides=[{"matcher": {"id": "byName", "options": "failed"},
                                    "properties": [{"id": "color", "value": {"mode": "fixed", "fixedColor": "red"}}]}]))
    p.append(timeseries("Connections",
                        [q(f"increase(nuki_connects_total{{{I}}}[$__interval])", "attempts"),
                         q(f"increase(nuki_connect_failures_total{{{I}}}[$__interval])", "failed")],
                        L.place(8, 8), bars=True, decimals=0,
                        overrides=[{"matcher": {"id": "byName", "options": "failed"},
                                    "properties": [{"id": "color", "value": {"mode": "fixed", "fixedColor": "red"}}]}]))
    p.append(timeseries("Advertisements / min",
                        [q(f"rate(nuki_advertisements_total{{{I}}}[$__rate_interval]) * 60", "{{instance}}")],
                        L.place(8, 8), decimals=0, description="Received by the beacon scan, from any device."))
    p.append(timeseries("Last beacon / last state", [q(f"nuki_beacon_age_seconds{{{I}}}", "beacon"),
                                                      q(f"nuki_state_age_seconds{{{I}}}", "state")],
                        L.place(12, 8), unit="s"))
    p.append(timeline("Paired / scanning", [q(f"nuki_paired{{{I}}}", "paired"), q(f"nuki_scanning{{{I}}}", "scanning")],
                      L.place(12, 8), OK_FAIL))
    return dashboard("gateways-nuki", "Nuki", p, "nuki_paired", "Nuki gateway: lock, door, battery and Bluetooth.")


def main():
    OUT.mkdir(exist_ok=True)
    for d in (overview(), enocean(), ble(), nuki()):
        path = OUT / f"{d['uid'].removeprefix('gateways-')}.json"
        path.write_text(json.dumps(d, indent=2) + "\n")
        print("wrote", path)


if __name__ == "__main__":
    main()
