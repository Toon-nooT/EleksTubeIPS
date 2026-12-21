#ifndef DIAGNOSTICS_H
#define DIAGNOSTICS_H

/*
 * Diagnostics that survive a restart, see docs/features/10-diagnostics.md in the fork.
 *
 * - Heartbeats: the clock, Wi-Fi and LED tasks report in. If one stops for too long, the clock
 *   records which task and where, then crashes on purpose so the core dump shows every task's stack,
 *   and restarts. Without this a stuck clock task leaves the displays dark until a power cycle.
 * - A small event log in LittleFS (/diag/events.log): boots and why, stalls, core dumps, Wi-Fi, time
 *   sync, weather and unpack failures, display on/off, and an "alive" line every 30 minutes, so the
 *   last minutes before a power cycle can be read afterwards.
 * - The core dump's summary on the Info page, and the dump itself at /diag/coredump.elf.
 *
 * Built only with -D DIAGNOSTICS. Without it the DIAG_ macros compile to nothing.
 */

#ifdef DIAGNOSTICS

#include <Arduino.h>
#include <FS.h>
#include <ArduinoJson.h>

class AsyncWebServer;

namespace Diagnostics {
	enum Task : uint8_t { CLOCK, WIFI, LED, TASK_COUNT };

	// After LittleFS is mounted. Logs this boot, and what the last one left behind.
	void begin(fs::FS &fs, const char *revision);
	// The task is alive. Cheap: call it every loop.
	void beat(Task task);
	// Where the task is now, kept across a restart. A string literal.
	void at(Task task, const char *where);
	// A line for the event log, printf style. Never blocks; dropped if the log is busy.
	void event(const char *format, ...) __attribute__((format(printf, 1, 2)));
	// Fields for the Info page
	void status(JsonVariant value);
	// GET /diag/coredump.elf
	void addRoutes(AsyncWebServer *server);
}

#define DIAG_BEAT(task) Diagnostics::beat(Diagnostics::task)
#define DIAG_AT(task, where) Diagnostics::at(Diagnostics::task, where)
#define DIAG_EVENT(...) Diagnostics::event(__VA_ARGS__)

#else

#define DIAG_BEAT(task)
#define DIAG_AT(task, where)
#define DIAG_EVENT(...)

#endif

#endif
