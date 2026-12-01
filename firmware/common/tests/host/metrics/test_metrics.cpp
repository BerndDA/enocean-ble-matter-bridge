/*
 * Host tests for the metrics writer: label escaping, and that the chunks concatenate to the
 * output written in one go, for every chunk size down to the longest line.
 */

#include "metrics.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

using Gateway::Web::Labels;
using Gateway::Web::Metrics;

static int sFailures;

#define CHECK(cond)                                                                                          \
	do {                                                                                                 \
		if (!(cond)) {                                                                               \
			fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond);             \
			sFailures++;                                                                         \
		}                                                                                            \
	} while (0)

static void Write(Metrics &m)
{
	m.Gauge("gateway_uptime_seconds", 12345);
	m.Counter("gateway_boots_total", 7);

	Labels info;
	info.Add("app", "enocean").Add("version", "1.2.3");
	m.Info("gateway_info", info);

	m.Family("enocean_device_rssi_dbm", "gauge");
	for (int i = 0; i < 16; i++) {
		char id[12];
		Labels l;

		snprintf(id, sizeof(id), "%08X", 0x05120000 + i);
		l.Add("endpoint", i + 3).Add("id", id).Add("name", "Wohnzimmer \"Decke\"");
		m.Sample("enocean_device_rssi_dbm", -60 - i, &l);
	}
	m.Gauge("enocean_seen_senders", 4);
}

static void TestLabels()
{
	Labels l;

	CHECK(l.Empty());
	l.Add("name", "a\"b\\c\nd").Add("n", -5);
	CHECK(strcmp(l.Text(), "name=\"a\\\"b\\\\c\\nd\",n=\"-5\"") == 0);

	/* A label that does not fit is dropped, the earlier ones stay. */
	char big[300];
	memset(big, 'x', sizeof(big) - 1);
	big[sizeof(big) - 1] = '\0';
	Labels t;
	t.Add("a", "1").Add("big", big).Add("b", "2");
	CHECK(strcmp(t.Text(), "a=\"1\",b=\"2\"") == 0);

	/* With a length, e.g. a CharSpan */
	Labels s;
	s.Add("label", "abcdef", 3);
	CHECK(strcmp(s.Text(), "label=\"abc\"") == 0);
}

static void TestFormat()
{
	char buf[256];
	Metrics m(buf, sizeof(buf), 0);
	Labels l;

	l.Add("part", "data");
	m.Gauge("up", 1);
	m.Counter("errors_total", 3, &l);
	CHECK(m.Complete());
	CHECK(m.Length() == strlen("# TYPE up gauge\nup 1\n# TYPE errors_total counter\nerrors_total{part=\"data\"} 3\n"));
	CHECK(memcmp(buf, "# TYPE up gauge\nup 1\n# TYPE errors_total counter\nerrors_total{part=\"data\"} 3\n", m.Length()) ==
	      0);
	CHECK(m.NextLine() == 4);
}

static void TestFixed()
{
	char buf[256];
	Metrics m(buf, sizeof(buf), 0);

	m.Fixed("t", 2153, 2);
	m.Fixed("t", -5, 2);
	m.Fixed("t", -2153, 2);
	m.Fixed("v", 2950, 3);
	m.Fixed("i", 42, 0);
	m.Fixed("z", 0, 2);
	buf[m.Length()] = '\0';
	CHECK(strcmp(buf, "t 21.53\nt -0.05\nt -21.53\nv 2.950\ni 42\nz 0.00\n") == 0);
}

static void TestChunks()
{
	static char whole[8192];
	Metrics all(whole, sizeof(whole), 0);

	Write(all);
	CHECK(all.Complete());

	const size_t total = all.Length();
	size_t longest = 0;

	for (size_t i = 0, start = 0; i < total; i++) {
		if (whole[i] == '\n') {
			longest = longest > i + 1 - start ? longest : i + 1 - start;
			start = i + 1;
		}
	}

	/* Every chunk size that fits the longest line, plus the terminating NUL vsnprintf needs. */
	for (size_t size = longest + 1; size <= total + 1; size++) {
		static char joined[8192];
		char *buf = static_cast<char *>(malloc(size));
		size_t length = 0;
		uint32_t line = 0;
		int chunks = 0;

		for (;;) {
			Metrics m(buf, size, line);

			Write(m);
			CHECK(!m.Stuck());
			if (m.Stuck() || ++chunks > 1000) {
				break;
			}
			memcpy(joined + length, buf, m.Length());
			length += m.Length();
			line = m.NextLine();
			if (m.Complete()) {
				break;
			}
		}
		free(buf);
		CHECK(length == total && memcmp(joined, whole, total) == 0);
		if (length != total || memcmp(joined, whole, total) != 0) {
			fprintf(stderr, "  chunk size %zu\n", size);
			return;
		}
	}

	/* A buffer smaller than the longest line gets stuck instead of looping. */
	char tiny[16];
	Metrics stuck(tiny, sizeof(tiny), 0);
	Write(stuck);
	CHECK(stuck.Stuck());
}

int main()
{
	TestLabels();
	TestFormat();
	TestFixed();
	TestChunks();
	if (sFailures) {
		fprintf(stderr, "%d check(s) failed\n", sFailures);
		return 1;
	}
	printf("metrics: all tests passed\n");
	return 0;
}
