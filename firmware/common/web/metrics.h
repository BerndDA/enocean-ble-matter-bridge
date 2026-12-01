/*
 * Prometheus metrics for GET /metrics (web_server.h): a writer for the text exposition format
 * (version 0.0.4) and the metrics every gateway shares. An app adds its own families.
 *
 * The output is sent in chunks through the status JSON buffer: every chunk runs the app's writer
 * again and keeps the lines from the first one not yet sent that fit. Lines before it are only
 * counted, not formatted. The writer must therefore produce the same lines in the same order on
 * every run; values may change in between. A line that appears or disappears between two chunks
 * (a device heard for the first time) shifts the rest by one: that scrape gets a duplicate or a
 * missing line, the next one is fine.
 *
 * Header-only apart from WriteCommonMetrics, so the host test can use it.
 */

#pragma once

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

namespace Gateway::Web
{

/* Label set of one sample, without the braces: endpoint="3",id="0512ABCD",name="Küche".
 * A label that does not fit is left out; the others stay valid. */
class Labels {
public:
	Labels &Add(const char *key, const char *value, size_t length = SIZE_MAX)
	{
		const size_t start = mLength;

		if (!Append(start ? ",%s=\"" : "%s=\"", key)) {
			return Drop(start);
		}
		for (size_t i = 0; i < length && value[i]; i++) {
			const char c = value[i];
			const bool ok = c == '\\' || c == '"' ? Append("\\%c", c) :
					c == '\n'	      ? Append("\\n") :
								Append("%c", c);
			if (!ok) {
				return Drop(start);
			}
		}
		if (!Append("\"")) {
			return Drop(start);
		}
		return *this;
	}

	Labels &Add(const char *key, long long value)
	{
		char text[24];

		snprintf(text, sizeof(text), "%lld", value);
		return Add(key, text);
	}

	bool Empty() const { return mLength == 0; }
	const char *Text() const { return mText; }

private:
	bool Append(const char *fmt, ...)
	{
		va_list args;
		va_start(args, fmt);
		const int n = vsnprintf(mText + mLength, sizeof(mText) - mLength, fmt, args);
		va_end(args);
		if (n < 0 || size_t(n) >= sizeof(mText) - mLength) {
			return false;
		}
		mLength += size_t(n);
		return true;
	}

	Labels &Drop(size_t start)
	{
		mLength = start;
		mText[start] = '\0';
		return *this;
	}

	char mText[192] = "";
	size_t mLength = 0;
};

/* Writes the lines from @p firstLine on into @p buf until it is full. */
class Metrics {
public:
	Metrics(char *buf, size_t size, uint32_t firstLine) : mBuf(buf), mSize(size), mFirstLine(firstLine) {}

	/* Starts a family ("gauge" or "counter"); its samples must follow before the next one. */
	void Family(const char *name, const char *type) { Line("# TYPE %s %s", name, type); }

	void Sample(const char *name, long long value, const Labels *labels = nullptr)
	{
		char text[24];

		snprintf(text, sizeof(text), "%lld", value);
		SampleText(name, text, labels);
	}

	/* A value in units of 10^-@p decimals, e.g. 2153 with 2 decimals for 21.53 degC. */
	void Fixed(const char *name, long long value, unsigned decimals, const Labels *labels = nullptr)
	{
		unsigned long long scale = 1;
		const unsigned long long magnitude = value < 0 ? 0ULL - (unsigned long long)value : (unsigned long long)value;
		char text[32];

		for (unsigned i = 0; i < decimals; i++) {
			scale *= 10;
		}
		if (decimals) {
			snprintf(text, sizeof(text), "%s%llu.%0*llu", value < 0 ? "-" : "", magnitude / scale, int(decimals),
				 magnitude % scale);
		} else {
			snprintf(text, sizeof(text), "%lld", value);
		}
		SampleText(name, text, labels);
	}

	/* A family with a single sample. */
	void Gauge(const char *name, long long value, const Labels *labels = nullptr)
	{
		Family(name, "gauge");
		Sample(name, value, labels);
	}

	void Counter(const char *name, long long value, const Labels *labels = nullptr)
	{
		Family(name, "counter");
		Sample(name, value, labels);
	}

	/* Info metric: the labels carry the information, the value is 1. */
	void Info(const char *name, const Labels &labels) { Gauge(name, 1, &labels); }

	size_t Length() const { return mLength; }
	/* All lines are written: this chunk is the last one. */
	bool Complete() const { return !mFull; }
	/* A single line is larger than the whole buffer: no chunk can take it. */
	bool Stuck() const { return mFull && mLength == 0; }
	/* The first line of the next chunk. */
	uint32_t NextLine() const { return mLine; }

private:
	void SampleText(const char *name, const char *value, const Labels *labels)
	{
		if (labels && !labels->Empty()) {
			Line("%s{%s} %s", name, labels->Text(), value);
		} else {
			Line("%s %s", name, value);
		}
	}

	void Line(const char *fmt, ...)
	{
		if (mFull || mLine++ < mFirstLine) {
			return;
		}
		va_list args;
		va_start(args, fmt);
		const int n = vsnprintf(mBuf + mLength, mSize - mLength, fmt, args);
		va_end(args);
		/* The '\n' takes the place of vsnprintf's terminating NUL. */
		if (n < 0 || size_t(n) >= mSize - mLength) {
			mFull = true;
			mLine--; /* this line starts the next chunk */
			return;
		}
		mBuf[mLength + size_t(n)] = '\n';
		mLength += size_t(n) + 1;
	}

	char *mBuf;
	size_t mSize;
	size_t mLength = 0;
	uint32_t mFirstLine;
	uint32_t mLine = 0;
	bool mFull = false;
};

/* gateway_info, uptime, heap, Thread and Matter families. @p app names the gateway
 * ("enocean", "ble", "nuki"). Matter thread, without the OpenThread lock. */
void WriteCommonMetrics(Metrics &m, const char *app);

} /* namespace Gateway::Web */
