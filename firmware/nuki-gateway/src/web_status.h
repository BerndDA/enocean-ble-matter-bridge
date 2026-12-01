/*
 * Status JSON of the Nuki gateway for the web page (src/web/index.html):
 * system, Thread, Matter, the lock (Bluetooth link, state, battery) and the two Matter endpoints.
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

/* A Gateway::Web::MetricsWriter: Matter thread, called once per chunk. For now only the metrics
 * every gateway has (system, Thread, Matter). */
void WriteWebMetrics(Web::Metrics &m);

} /* namespace Gateway */
