#ifdef DIAGNOSTICS

#include "Diagnostics.h"
#include <ESPAsyncWebServer.h>
#include <WiFi.h>
#include <time.h>
extern "C" {
#include "esp_core_dump.h"
#include "esp_spi_flash.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
}

extern void fsChanged();

namespace Diagnostics {

// Two files of at most this much, about 300 lines each: a week or more at the usual rate
static const char *LOG_DIR = "/diag";
static const char *LOG = "/diag/events.log";
static const char *OLD_LOG = "/diag/events.old.log";
static const char *SEEN_DUMP = "/diag/coredump.seen";
static const size_t LOG_LIMIT = 24 * 1024;
static const uint32_t ALIVE_MS = 30 * 60 * 1000;
static const uint32_t CHECK_US = 5 * 1000 * 1000;

// How long each task may go without a heartbeat. Unpacking a big set takes about 10 s and beats as it
// goes; connecting to Wi-Fi holds the Wi-Fi task for up to 10 s.
static const uint32_t LIMIT_MS[TASK_COUNT] = { 90 * 1000, 120 * 1000, 30 * 1000 };
static const char *TASK_NAMES[TASK_COUNT] = { "clock", "Wi-Fi", "LED" };

static const size_t LINE = 200;	// Room for a core dump's backtrace
static const size_t WHERE = 24;

struct TaskState {
	uint32_t beat;			// millis() of the last heartbeat, 0 before the first
	char where[WHERE];
};

// In RTC memory that a restart or a crash leaves alone. A power cut clears it, which is what the
// "alive" lines in the log are for.
struct Record {
	uint32_t magic;
	uint32_t boots;
	uint32_t uptimeMs;		// when the monitor last looked
	time_t now;				// the time then, 0 if not known
	TaskState tasks[TASK_COUNT];
	int32_t stalled;		// the task that stopped, or -1
	uint32_t stalledMs;
};
static const uint32_t MAGIC = 0x44494147;	// "DIAG"
RTC_NOINIT_ATTR static Record rec;

static Record prev;				// What the last boot left behind, if anything
static bool prevValid = false;
static fs::FS *logFs = NULL;
static QueueHandle_t queue = NULL;
static String lastBoot;
static String coreDump = "none";
static volatile bool crashing = false;
static volatile int testStall = -1;		// POST /diag/test?what=stall makes this task stop in at()

static String htmlSafe(String s) {
	s.replace("&", "&amp;");
	s.replace("<", "&lt;");
	s.replace(">", "&gt;");
	return s;
}

static const char *resetReason(esp_reset_reason_t reason) {
	switch (reason) {
	case ESP_RST_POWERON: return "power on";
	case ESP_RST_EXT: return "reset pin";
	case ESP_RST_SW: return "restart";
	case ESP_RST_PANIC: return "crash";
	case ESP_RST_INT_WDT: return "interrupt watchdog";
	case ESP_RST_TASK_WDT: return "task watchdog";
	case ESP_RST_WDT: return "other watchdog";
	case ESP_RST_DEEPSLEEP: return "deep sleep";
	case ESP_RST_BROWNOUT: return "brownout (power dipped)";
	case ESP_RST_SDIO: return "SDIO";
	default: return "unknown";
	}
}

// "2026-12-21 08:57:03" if the time is known, otherwise "-"
static void formatTime(time_t t, char *out, size_t size) {
	struct tm tm;
	if (t > 1600000000 && localtime_r(&t, &tm)) {
		strftime(out, size, "%Y-%m-%d %H:%M:%S", &tm);
	} else {
		snprintf(out, size, "-");
	}
}

static void formatUptime(uint32_t ms, char *out, size_t size) {
	uint32_t s = ms / 1000;
	snprintf(out, size, "%ud%02u:%02u:%02u", s / 86400, (s / 3600) % 24, (s / 60) % 60, s % 60);
}

static void append(const char *line) {
	if (logFs == NULL) return;
	fs::File f = logFs->open(LOG, FILE_APPEND);
	if (!f) return;
	f.println(line);
	size_t size = f.size();
	f.close();
	if (size > LOG_LIMIT) {
		logFs->remove(OLD_LOG);
		logFs->rename(LOG, OLD_LOG);
	}
	fsChanged();
}

static void writerTaskFn(void *) {
	char line[LINE];
	while (true) {
		if (xQueueReceive(queue, line, pdMS_TO_TICKS(ALIVE_MS)) != pdTRUE) {
			// Nothing for a while: say the clock is still alive, so a later power cut shows when it stopped
			char where[WHERE];
			strlcpy(where, rec.tasks[CLOCK].where, sizeof(where));
			event("alive, heap %u free, %u lowest, %u largest block, clock task at '%s'",
				heap_caps_get_free_size(MALLOC_CAP_8BIT), heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT),
				heap_caps_get_largest_free_block(MALLOC_CAP_8BIT), where);
			continue;
		}
		append(line);
	}
}

static void check(void *) {
	uint32_t now = millis();
	rec.uptimeMs = now;
	rec.now = time(NULL);
	if (crashing) return;

	for (int t = 0; t < TASK_COUNT; t++) {
		uint32_t beat = rec.tasks[t].beat;
		if (beat != 0 && now - beat > LIMIT_MS[t]) {
			crashing = true;
			rec.stalled = t;
			rec.stalledMs = now - beat;
			// Crash rather than restart: the core dump then holds every task's stack, including where
			// the stuck one is waiting
			ets_printf("Diagnostics: the %s task has been stuck at '%s' for %u ms, crashing for a core dump\n",
				TASK_NAMES[t], rec.tasks[t].where, rec.stalledMs);
			abort();
		}
	}
}

static void logCoreDump() {
	if (esp_core_dump_image_check() != ESP_OK) return;	// None, or not a valid one

	esp_core_dump_summary_t *summary = (esp_core_dump_summary_t *)malloc(sizeof(esp_core_dump_summary_t));
	if (summary == NULL) return;
	if (esp_core_dump_get_summary(summary) == ESP_OK) {
		char bt[16 * 11 + 1] = "";
		for (uint32_t i = 0; i < summary->exc_bt_info.depth && i < 16; i++) {
			snprintf(bt + strlen(bt), sizeof(bt) - strlen(bt), " 0x%08x", summary->exc_bt_info.bt[i]);
		}
		char text[96 + sizeof(bt)];
		snprintf(text, sizeof(text), "task '%.16s', pc 0x%08x, cause %u, backtrace%s%s",
			summary->exc_task, summary->exc_pc, summary->ex_info.exc_cause, bt,
			summary->exc_bt_info.corrupted ? " (corrupted)" : "");
		coreDump = htmlSafe(text);

		// Log each dump once: it stays in flash until the next one
		char id[40];
		snprintf(id, sizeof(id), "%08x %08x %.16s", summary->exc_tcb, summary->exc_pc, (const char *)summary->app_elf_sha256);
		String seen;
		fs::File f = logFs->open(SEEN_DUMP, FILE_READ);
		if (f) {
			seen = f.readString();
			f.close();
		}
		if (seen != id) {
			event("core dump: %s", text);
			f = logFs->open(SEEN_DUMP, FILE_WRITE);
			if (f) {
				f.print(id);
				f.close();
			}
		}
	}
	free(summary);
}

static void onWiFiEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
	// Reconnecting can fail every few seconds, so log the first disconnect and the reconnect, not each try
	static bool down = false;
	static uint32_t downSince = 0;
	static uint32_t tries = 0;

	if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
		if (!down) {
			down = true;
			downSince = millis();
			tries = 0;
			Diagnostics::event("Wi-Fi disconnected, reason %u", info.wifi_sta_disconnected.reason);
		} else {
			tries++;
		}
	} else if (event == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
		if (down) {
			Diagnostics::event("Wi-Fi connected again after %u s and %u failed tries", (millis() - downSince) / 1000, tries);
			down = false;
		} else {
			Diagnostics::event("Wi-Fi connected, signal %d dBm", WiFi.RSSI());
		}
	}
}

void begin(fs::FS &fs, const char *revision) {
	logFs = &fs;
	fs.mkdir(LOG_DIR);

	esp_reset_reason_t reason = esp_reset_reason();
	prevValid = rec.magic == MAGIC && reason != ESP_RST_POWERON;
	if (prevValid) {
		prev = rec;
		for (int t = 0; t < TASK_COUNT; t++) prev.tasks[t].where[WHERE - 1] = 0;
	}
	memset(&rec, 0, sizeof(rec));
	rec.magic = MAGIC;
	rec.boots = prevValid ? prev.boots + 1 : 1;
	rec.stalled = -1;

	queue = xQueueCreate(10, LINE);
	xTaskCreatePinnedToCore(writerTaskFn, "Diagnostics", 4096, NULL, tskIDLE_PRIORITY + 1, NULL, 0);

	event("boot, reset by %s, firmware %s", resetReason(reason), revision);
	lastBoot = resetReason(reason);

	if (prevValid) {
		char seen[24], up[20];
		formatTime(prev.now, seen, sizeof(seen));
		formatUptime(prev.uptimeMs, up, sizeof(up));
		event("before that: up %s, last seen %s, clock task at '%s', Wi-Fi task at '%s'",
			up, seen, prev.tasks[CLOCK].where, prev.tasks[WIFI].where);
		lastBoot += String(" after ") + up + " up, last seen " + seen;
		if (prev.stalled >= 0 && prev.stalled < TASK_COUNT) {
			event("the %s task had been stuck at '%s' for %u s, so the clock crashed itself for a core dump",
				TASK_NAMES[prev.stalled], prev.tasks[prev.stalled].where, prev.stalledMs / 1000);
			lastBoot += String(", the ") + TASK_NAMES[prev.stalled] + " task was stuck at '" + prev.tasks[prev.stalled].where + "'";
		}
	}
	lastBoot = htmlSafe(lastBoot);

	logCoreDump();

	WiFi.onEvent(onWiFiEvent);

	const esp_timer_create_args_t args = { .callback = check, .arg = NULL, .dispatch_method = ESP_TIMER_TASK, .name = "diag" };
	esp_timer_handle_t timer;
	if (esp_timer_create(&args, &timer) == ESP_OK) {
		esp_timer_start_periodic(timer, CHECK_US);
	}
}

void beat(Task task) {
	uint32_t now = millis();
	rec.tasks[task].beat = now == 0 ? 1 : now;
}

void at(Task task, const char *where) {
	strlcpy(rec.tasks[task].where, where, WHERE);
	beat(task);
	if (testStall == task) {
		testStall = -1;
		strlcpy(rec.tasks[task].where, "test stall", WHERE);
		while (true) vTaskDelay(pdMS_TO_TICKS(1000));	// Until the monitor notices
	}
}

void event(const char *format, ...) {
	if (queue == NULL) return;

	char line[LINE];
	char when[24], up[20];
	formatTime(time(NULL), when, sizeof(when));
	formatUptime(millis(), up, sizeof(up));
	int n = snprintf(line, sizeof(line), "%s up %s ", when, up);

	va_list args;
	va_start(args, format);
	vsnprintf(line + n, sizeof(line) - n, format, args);
	va_end(args);

	xQueueSend(queue, line, 0);
}

void status(JsonVariant value) {
	value["diag_last_boot"] = lastBoot;
	value["diag_core_dump"] = coreDump;
}

void addRoutes(AsyncWebServer *server) {
	// The raw core dump. Decode it with the firmware's .elf, see the fork's docs/features/10-diagnostics.md
	server->on("/diag/coredump.bin", HTTP_GET, [](AsyncWebServerRequest *request) {
		size_t addr = 0, size = 0;
		if (esp_core_dump_image_get(&addr, &size) != ESP_OK || size == 0) {
			request->send(404, "text/plain", "No core dump");
			return;
		}
		AsyncWebServerResponse *response = request->beginResponse("application/octet-stream", size,
			[addr, size](uint8_t *buffer, size_t maxLen, size_t index) -> size_t {
				size_t n = min(maxLen, size - index);
				return spi_flash_read(addr + index, buffer, n) == ESP_OK ? n : 0;
			});
		response->addHeader("Content-Disposition", "attachment; filename=\"coredump.bin\"");
		request->send(response);
	});

	// To check the diagnostics on a clock: what=stall stops the clock task, which the monitor should
	// notice within LIMIT_MS, then crash and restart; what=crash crashes at once. POST so that no
	// link or prefetch can trigger it.
	server->on("/diag/test", HTTP_POST, [](AsyncWebServerRequest *request) {
		String what = request->hasParam("what") ? request->getParam("what")->value() : "";
		if (what == "stall") {
			event("test: stalling the clock task");
			testStall = CLOCK;
			request->send(200, "text/plain", "The clock task stops now. Expect a restart within about 2 minutes.");
		} else if (what == "crash") {
			ets_printf("Diagnostics: test crash\n");
			abort();
		} else {
			request->send(400, "text/plain", "what=stall or what=crash");
		}
	});
}

}

#endif
