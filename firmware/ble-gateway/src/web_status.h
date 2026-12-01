/*
 * Status JSON of the BLE gateway for the web page (src/web/index.html):
 * system, Thread, Matter, bridged BTHome sensors and eQ-3 thermostats, devices heard.
 */

#pragma once

#include <stddef.h>

namespace Gateway
{
namespace Web
{
class Metrics;
}

/* A Gateway::Web::StatusWriter: Matter thread, returns 0 if the JSON does not fit. */
size_t WriteWebStatus(char *buf, size_t size);

/* A Gateway::Web::MetricsWriter: Matter thread, called once per chunk. The common metrics, the
 * bridged sensors (ble_sensor_*) and the readings of the BTHome devices heard (ble_device_*,
 * ble_thermostat_*). */
void WriteWebMetrics(Web::Metrics &m);

} /* namespace Gateway */
