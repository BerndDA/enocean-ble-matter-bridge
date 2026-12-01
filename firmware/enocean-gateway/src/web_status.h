/*
 * Status JSON of the EnOcean gateway for the web page (src/web/index.html):
 * system, Thread, Matter, TCM, bridged actuators and the senders heard.
 * The same as Prometheus metrics for GET /metrics, apart from the senders heard (only their count).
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

/* A Gateway::Web::MetricsWriter: Matter thread, called once per chunk. */
void WriteWebMetrics(Web::Metrics &m);

} /* namespace Gateway */
