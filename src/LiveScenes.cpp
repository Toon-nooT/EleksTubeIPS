#include "LiveClock.h"

/*
 * Live faces that are a small scene: a typist at a terminal, a cat on a shelf... Each one paints whole rows of
 * pixels, whatever is on them, and says nothing about what changed. The canvas finds that out: of each stretch
 * of 27 pixels it keeps a checksum, and only sends those that are different from last time.
 *
 * What a scene has to remember is in the memory of the particles, which it doesn't use. Most need nothing but
 * the digit, the one before it, and how many frames ago it changed.
 */

static const int16_t WIDE = LiveClock::WIDTH, HIGH = LiveClock::HEIGHT;
static const uint8_t POINTS = LiveClock::POINTS;

static int32_t rootOf(int32_t v) {
	int32_t r = 0;
	for (int32_t bit = 1 << 14; bit > 0; bit >>= 1) {
		if ((r + bit) * (r + bit) <= v) {
			r += bit;
		}
	}
	return r;
}

static int32_t least(int32_t a, int32_t b) { return a < b ? a : b; }
static int32_t most(int32_t a, int32_t b) { return a > b ? a : b; }
static int32_t size(int32_t a) { return a < 0 ? -a : a; }
static int32_t within(int32_t v, int32_t low, int32_t high) { return v < low ? low : v > high ? high : v; }

// A number that's always the same for the same place, and looks like none in particular
static uint32_t chance(uint32_t a, uint32_t b = 0) {
	uint32_t v = (a * 374761393u + b * 668265263u) ^ 0x5bd1e995;
	v = (v ^ (v >> 13)) * 1274126177u;
	return v ^ (v >> 16);
}

// From 0 to 256 as t goes from 0 to of: slow at both ends
static int32_t gently(int32_t t, int32_t of) {
	t = within(t * 256 / of, 0, 256);
	return t * t * (768 - 2 * t) >> 16;
}

// How much of each pixel in a row a shape covers, 0 to 255
struct Cover {
	uint8_t at[LiveClock::WIDTH];

	void clear() {
		for (uint8_t &v : at) {
			v = 0;
		}
	}

	// From from to to, in 1/8 pixel
	void run(int32_t from, int32_t to) {
		from = most(from, 0);
		to = least(to, WIDE * 8);
		if (to <= from) {
			return;
		}
		int16_t a = from >> 3, b = (to - 1) >> 3;
		if (a == b) {
			at[a] = most(at[a], least((to - from) * 32, 255));
			return;
		}
		at[a] = most(at[a], least((8 - (from & 7)) * 32, 255));
		for (int16_t x = a + 1; x < b; x++) {
			at[x] = 255;
		}
		at[b] = most(at[b], least((((to - 1) & 7) + 1) * 32, 255));
	}
};

// A digit as points along its strokes, in 1/8 pixel, to be moved about and drawn with a round pen
struct Pen {
	int16_t x[POINTS], y[POINTS];
	uint8_t n = 0;
	uint8_t half[130];
	int16_t radius = 0;
	// The points by height, in bands of 8 pixels: each one's next in its band. So a row only looks at a few.
	uint8_t band[32], next[POINTS];

	// A glyph around cx, cy in pixels, its size in 1/256
	void trace(char glyph, int16_t cx, int16_t cy, int32_t wide, int32_t high) {
		const uint8_t (*points)[2] = LiveClock::pointsOf(glyph);
		n = points == nullptr ? 0 : POINTS;
		for (uint8_t i = 0; i < n; i++) {
			x[i] = cx * 8 + (points[i][0] - 67) * wide / 32;
			y[i] = cy * 8 + (points[i][1] - 134) * high / 32;
		}
	}

	// In 1/8 pixel, up to 128. After this its points have to stay where they are.
	void thick(int16_t r) {
		for (uint8_t &b : band) {
			b = 255;
		}
		for (uint8_t i = n; i-- > 0;) {
			uint8_t b = within((y[i] >> 6) + 1, 0, 31);
			next[i] = band[b];
			band[b] = i;
		}
		radius = r;
		for (int16_t i = 0; i < r; i++) {
			half[i] = rootOf(r * r - i * i);
		}
	}

	void row(int16_t line, Cover &cover, int16_t dx = 0, int16_t dy = 0, uint8_t from = 0, uint8_t to = 255) const {
		int32_t at = line * 8 + 4 - dy;
		bool thin = radius < 60;
		int32_t beside = radius + (thin ? 64 : 0);
		int16_t first = within(((at - beside) >> 6) + 1, 0, 31), last = within(((at + beside) >> 6) + 1, 0, 31);
		for (int16_t b = first; b <= last; b++) {
			for (uint8_t i = band[b]; i < n; i = next[i]) {
				if (i < from || i >= to) {
					continue;
				}
				spot(at, x[i] + dx, y[i], cover);
				// A thin pen needs points in between, but not from one stroke to the next
				if (thin && i + 1 < n && i + 1 < to && size(x[i + 1] - x[i]) + size(y[i + 1] - y[i]) < 120) {
					spot(at, (x[i] + x[i + 1]) / 2 + dx, (y[i] + y[i + 1]) / 2, cover);
				}
			}
		}
	}

	void spot(int32_t at, int32_t px, int32_t py, Cover &cover) const {
		int32_t away = size(at - py);
		if (away < radius) {
			cover.run(px - half[away], px + half[away]);
		}
	}

	// Its lowest point
	uint8_t foot() const {
		uint8_t low = 0;
		for (uint8_t i = 1; i < n; i++) {
			low = y[i] > y[low] ? i : low;
		}
		return low;
	}
};

struct LiveClock::Canvas {
	LiveClock &clock;
	uint8_t display;
	int16_t bottom;
	Push push;
	void *context;
	uint16_t *sums;
	bool all;
	uint16_t pixels[LiveClock::WIDTH];
	Cover cover;

	static const uint8_t PIECE = 27, PIECES = 5;

	uint16_t color(uint8_t i) const { return clock.colors[i]; }

	void fill(uint8_t i) {
		uint16_t c = color(i);
		for (uint16_t &p : pixels) {
			p = c;
		}
	}

	void dot(int16_t x, uint8_t i, uint8_t part = 8) {
		if (x >= 0 && x < WIDE) {
			pixels[x] = part >= 8 ? color(i) : clock.blend(pixels[x], color(i), part);
		}
	}

	void span(int32_t from, int32_t to, uint8_t i) {
		uint8_t first = 0, last = 0;
		clock.fillRun(pixels, from, to, color(i), first, last);
	}

	// What the cover has, in one colour, part of 8
	void paint(uint8_t i, uint8_t part = 8) {
		uint16_t c = color(i);
		for (int16_t x = 0; x < WIDE; x++) {
			if (cover.at[x]) {
				uint8_t much = cover.at[x] * part >> 5;
				much = cover.at[x] == 255 ? part : much / 8;
				pixels[x] = much >= 8 ? c : clock.blend(pixels[x], c, much);
			}
		}
	}

	void disc(int32_t x, int32_t y, int32_t r, int16_t line, uint8_t i) { oval(x, y, r, r, line, i); }
	// All in 1/8 pixel but the line
	void oval(int32_t x, int32_t y, int32_t rx, int32_t ry, int16_t line, uint8_t i) {
		int32_t dy = line * 8 + 4 - y;
		if (size(dy) < ry) {
			int32_t half = rx * rootOf((ry * ry - dy * dy)) / ry;
			span(x - half, x + half, i);
		}
	}

	// Sends what's new on this row
	void put(int16_t y) {
		if (y >= bottom) {
			return;
		}
		uint16_t *sum = sums + y * PIECES;
		int8_t from = -1;
		for (uint8_t p = 0; p <= PIECES; p++) {
			bool changed = false;
			if (p < PIECES) {
				uint32_t s = 2166136261u;
				for (uint8_t i = 0; i < PIECE; i++) {
					s = (s ^ pixels[p * PIECE + i]) * 16777619u;
				}
				uint16_t v = s ^ (s >> 16);
				changed = all || v != sum[p];
				sum[p] = v;
			}
			if (changed && from < 0) {
				from = p;
			} else if (!changed && from >= 0) {
				push(context, from * PIECE, y, (p - from) * PIECE, 1, pixels + from * PIECE);
				from = -1;
			}
		}
	}
};

// ---- What they have in common ----

// Colours from one to the next: { from which number, red, green, blue }, until the next one starts
struct Tone {
	uint8_t at, r, g, b;
};

template <size_t N> static void mixTones(uint16_t *colors, const Tone (&tones)[N]) {
	for (size_t t = 0; t < N; t++) {
		uint16_t end = t + 1 < N ? tones[t + 1].at : LiveClock::COLORS;
		const Tone &a = tones[t], &b = tones[t + 1 < N ? t + 1 : t];
		for (uint16_t i = a.at; i < end; i++) {
			int32_t k = i - a.at, of = end - a.at;
			uint8_t r = a.r + (b.r - a.r) * k / of, g = a.g + (b.g - a.g) * k / of, bl = a.b + (b.b - a.b) * k / of;
			colors[i] = (r >> 3) << 11 | (g >> 2) << 5 | bl >> 3;
		}
	}
}

void LiveClock::setSceneColors() {
	// Eight bright ones for what comes in many colours: 200 + 6 * n, from dark to light
	static const uint8_t bright[8][3] = { { 228, 52, 60 }, { 250, 146, 30 }, { 246, 208, 50 }, { 70, 190, 80 },
		{ 40, 170, 214 }, { 70, 96, 226 }, { 160, 80, 214 }, { 240, 96, 160 } };
	switch (style) {
		case TERMINAL: {	// The yellowish green of old phosphor
			static const Tone tones[] = { { 0, 0, 2, 0 }, { 32, 5, 32, 7 }, { 86, 26, 122, 24 }, { 150, 92, 232, 58 }, { 199, 214, 255, 156 } };
			mixTones(colors, tones);
			break;
		}
		case SANDGLASS: {	// The dark, glass, and sand from 64
			static const Tone tones[] = { { 0, 8, 9, 16 }, { 32, 34, 40, 58 }, { 48, 96, 116, 148 }, { 63, 214, 232, 246 }, { 64, 128, 82, 30 }, { 128, 255, 214, 128 } };
			mixTones(colors, tones);
			break;
		}
		case SHOAL: {	// Water from the bottom up, and what's white
			static const Tone tones[] = { { 0, 2, 12, 34 }, { 60, 6, 56, 108 }, { 120, 40, 150, 190 }, { 180, 200, 240, 246 }, { 199, 255, 255, 255 } };
			mixTones(colors, tones);
			break;
		}
		case BLACKHOLE: {	// Space, the hot disc from 40, and light from 140
			static const Tone tones[] = { { 0, 0, 0, 0 }, { 20, 8, 6, 26 }, { 40, 30, 8, 4 }, { 90, 220, 90, 20 }, { 139, 255, 226, 150 }, { 140, 60, 80, 190 }, { 180, 150, 190, 255 }, { 199, 250, 252, 255 } };
			mixTones(colors, tones);
			break;
		}
		case CAT: {	// Night, the moon from 60, the cat from 100, wood from 120, the digit from 150
			static const Tone tones[] = { { 0, 10, 14, 44 }, { 59, 52, 58, 118 }, { 60, 214, 208, 178 }, { 99, 255, 250, 226 }, { 100, 8, 7, 14 }, { 119, 48, 44, 66 },
				{ 120, 62, 34, 20 }, { 149, 176, 112, 64 }, { 150, 150, 60, 40 }, { 180, 255, 150, 90 }, { 199, 255, 232, 200 } };
			mixTones(colors, tones);
			break;
		}
		case ZEN: {	// Sand, stones from 128, moss from 180
			static const Tone tones[] = { { 0, 122, 108, 88 }, { 64, 208, 194, 166 }, { 127, 255, 248, 228 }, { 128, 22, 24, 28 }, { 179, 134, 142, 150 }, { 180, 44, 70, 30 }, { 199, 120, 160, 70 } };
			mixTones(colors, tones);
			break;
		}
		case PINART: {
			static const Tone tones[] = { { 0, 6, 7, 11 }, { 60, 40, 46, 62 }, { 130, 112, 128, 154 }, { 190, 208, 222, 238 }, { 199, 255, 255, 255 } };
			mixTones(colors, tones);
			break;
		}
		case SKYLINE: {	// The sky, walls from 60, lit windows from 100, others from 160
			static const Tone tones[] = { { 0, 8, 10, 32 }, { 40, 60, 38, 88 }, { 59, 150, 74, 96 }, { 60, 10, 12, 22 }, { 99, 44, 48, 70 }, { 100, 180, 110, 30 }, { 130, 255, 206, 96 }, { 159, 255, 246, 204 },
				{ 160, 14, 18, 32 }, { 180, 34, 52, 84 }, { 199, 90, 130, 160 } };
			mixTones(colors, tones);
			break;
		}
		case JELLY: {	// The room, and the plate from 60
			static const Tone tones[] = { { 0, 255, 240, 224 }, { 59, 246, 204, 188 }, { 60, 176, 150, 156 }, { 99, 255, 255, 255 }, { 199, 255, 255, 255 } };
			mixTones(colors, tones);
			break;
		}
		case UFO: {	// Night, the ground from 60, metal from 90, the beam from 130, the digit from 160
			static const Tone tones[] = { { 0, 4, 6, 24 }, { 59, 44, 34, 92 }, { 60, 10, 12, 18 }, { 89, 60, 50, 52 }, { 90, 34, 40, 54 }, { 129, 226, 236, 246 }, { 130, 40, 90, 70 }, { 159, 190, 255, 200 },
				{ 160, 120, 200, 90 }, { 180, 210, 255, 140 }, { 199, 255, 255, 230 } };
			mixTones(colors, tones);
			break;
		}
		default: {	// PAINT and BLOCKFALL
			static const Tone tones[] = { { 0, 10, 11, 20 }, { 40, 34, 38, 58 }, { 100, 130, 140, 160 }, { 199, 255, 255, 255 } };
			mixTones(colors, tones);
		}
	}
	for (uint8_t c = 0; c < 8; c++) {
		for (int16_t i = 0; i < 6; i++) {
			int16_t part[3];
			for (uint8_t k = 0; k < 3; k++) {
				int16_t v = bright[c][k];
				part[k] = i < 4 ? v * (13 + i * 5) / 28 : v + (255 - v) * (i - 3) * 2 / 5;
			}
			colors[200 + c * 6 + i] = (part[0] >> 3) << 11 | (part[1] >> 2) << 5 | part[2] >> 3;
		}
	}
}
static uint8_t brightOf(uint8_t hue, uint8_t shade) { return 200 + (hue & 7) * 6 + shade; }

// A digit of 5 x 7 dots, as the first terminals had
static const uint8_t dots[14][7] = {
	{ 0x0e, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0e }, { 0x04, 0x0c, 0x04, 0x04, 0x04, 0x04, 0x0e }, { 0x0e, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1f },
	{ 0x1f, 0x01, 0x02, 0x06, 0x01, 0x11, 0x0e }, { 0x02, 0x06, 0x0a, 0x12, 0x1f, 0x02, 0x02 }, { 0x1f, 0x10, 0x1e, 0x01, 0x01, 0x11, 0x0e },
	{ 0x06, 0x08, 0x10, 0x1e, 0x11, 0x11, 0x0e }, { 0x1f, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 }, { 0x0e, 0x11, 0x11, 0x0e, 0x11, 0x11, 0x0e },
	{ 0x0e, 0x11, 0x11, 0x0f, 0x01, 0x02, 0x0c }, { 0x00, 0x04, 0x04, 0x00, 0x04, 0x04, 0x00 }, { 0x0e, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11 },
	{ 0x1e, 0x11, 0x11, 0x1e, 0x10, 0x10, 0x10 }, { 0x1f, 0x1f, 0x1f, 0x1f, 0x1f, 0x1f, 0x1f },
};
static const char BLOCK = 1;		// All of them
static uint8_t dotsOf(char glyph, int8_t row) {
	int8_t n = glyph >= '0' && glyph <= ':' ? glyph - '0' : glyph == 'a' ? 11 : glyph == 'p' ? 12 : glyph == BLOCK ? 13 : -1;
	return n < 0 || row < 0 || row > 6 ? 0 : dots[n][row];
}

// ---- A terminal: someone types the time, and corrects it from the right ----

struct Typist {
	char text[LiveClock::DISPLAYS];		// What's on the screen, and what's still glowing where it was
	char ghost[LiveClock::DISPLAYS];
	uint8_t glow[LiveClock::DISPLAYS];
	uint8_t typed, wait;
	uint8_t idle;
	uint8_t hum;		// Where the dark bar is that rolls down the screen
	uint8_t jolt, jolted;		// What's typed jumps aside for a moment, and on which display
};

void LiveClock::stepTerminal() {
	Typist &t = *(Typist *)scratch();
	t.hum++;
	for (uint8_t &g : t.glow) {		// Slow phosphor. In few steps, as each sends the whole digit again
		g = t.hum & 3 ? g : g * 5 / 8;
	}
	t.jolt -= t.jolt > 0;
	t.idle += t.idle < 250 ? 1 : -200;
	if (t.wait > 0) {
		t.wait--;
		return;
	}
	uint8_t places[DISPLAYS], n = 0, right = 0;		// The displays that have a digit
	for (uint8_t d = 0; d < DISPLAYS; d++) {
		if (glyphs[d] != NONE) {
			places[n++] = d;
		}
	}
	while (right < t.typed && right < n && t.text[places[right]] == shapes[places[right]]) {
		right++;
	}
	if (t.typed > right) {		// Backspace
		uint8_t d = t.typed <= n ? places[t.typed - 1] : DISPLAYS - 1;
		t.ghost[d] = t.text[d];
		t.glow[d] = 200;
		t.text[d] = 0;
		t.typed--;
		t.jolt = 4;
		t.jolted = d;
		t.wait = 1 + (random(4) == 0);
		t.idle = 0;
		if (t.typed == right) {
			t.wait += 2 + random(3);		// Finds the key
		}
	} else if (t.typed < n) {
		uint8_t d = places[t.typed++];
		t.text[d] = shapes[d];
		t.jolt = 4;
		t.jolted = d;
		t.wait = 1 + random(4);
		t.idle = 0;
	}
}

void LiveClock::drawTerminal(Canvas &c) {
	const Typist &t = *(Typist *)scratch();
	uint8_t d = c.display, place = 0, last = 0;
	for (uint8_t i = 0; i < DISPLAYS; i++) {
		if (glyphs[i] != NONE) {
			place += i < d;
			last = i;
		}
	}
	char glyph = place < t.typed ? t.text[d] : 0, ghost = t.glow[d] > 12 ? t.ghost[d] : 0;
	bool blink = t.idle % 25 < 13;
	if (place == t.typed) {
		glyph = blink ? BLOCK : 0;		// The cursor is where the next one goes
	}
	bool waiting = d == last && t.typed > place && blink;

	const int16_t DOT_WIDE = 19, DOT_HIGH = 24, LEFT = 10, TOP = 36;
	// One dot is six lines of the beam high, with the dark of the glass between them
	static const uint8_t beam[4] = { 150, 255, 150, 18 };
	auto lit = [](uint8_t b, int16_t n) -> int32_t { return n >= 0 && n < 5 ? b >> (4 - n) & 1 : 0; };
	for (int16_t y = 0; y < HEIGHT; y++) {
		int16_t row = y < TOP ? -1 : (y - TOP) / DOT_HIGH, in = y < TOP ? 0 : (y - TOP) % DOT_HIGH;
		uint8_t bits = dotsOf(glyph, row), old = dotsOf(ghost, row);
		int32_t line = beam[y & 3];
		uint8_t behind = (uint8_t)(y - t.hum);
		if (behind < 44) {
			line = line * 13 / 16;
		}
		// Light around the dots: how many are lit nearby
		int16_t near = in < DOT_HIGH / 2 ? row - 1 : row + 1, weight = size(in - DOT_HIGH / 2);
		uint8_t beside = dotsOf(glyph, near);
		// The glass is round: narrower at the top and the bottom, and its corners are dark
		int32_t up = size(y * 2 - 239), bend = 256 + up * up / 1800;
		int32_t corner = up > 196 ? (up - 196) * (up - 196) / 84 : 0;
		int16_t side = t.jolt > 0 && t.jolted == d ? 2 : 0;
		for (int16_t x = 0; x < WIDTH; x++) {
			int32_t off = size(x * 2 - 134), edge = 67 - off / 2 - corner;
			if (edge <= 0) {
				c.pixels[x] = 0;
				continue;
			}
			int16_t at = 67 + ((x - 67) * bend >> 8) - side - LEFT;
			int16_t column = at < 0 ? -1 : at / DOT_WIDE, part = at < 0 ? 0 : at % DOT_WIDE;
			int32_t here = lit(bits, column), left = lit(bits, column - 1), right = lit(bits, column + 1);
			int32_t v = 20 - up / 20 - off / 16;
			v += lit(beside, column) * weight * 3;
			if (here) {		// The beam takes a while to come on, and dips between two dots
				v += part < 3 && !left ? 70 + part * 45 : part == 0 || part == DOT_WIDE - 1 ? 165 : 205;
			} else {		// And to go off
				v += left ? 110 * (DOT_WIDE - part) * (DOT_WIDE - part) / (DOT_WIDE * DOT_WIDE) : 0;
				v += right && part > 11 ? (part - 11) * 7 : 0;
				v += lit(old, column) * t.glow[d] * 5 / 8;
			}
			if (waiting && x > 113 && x < 130 && y >= TOP && y < TOP + 7 * DOT_HIGH) {
				v += 200;
			}
			v = within(v, 0, 240) * line >> 8;
			v = edge < 8 ? v * edge / 8 : v;
			c.pixels[x] = colors[v > 199 ? 199 : v];
		}
		c.put(y);
	}
}

// ---- Digits of glass with sand in them ----

void LiveClock::drawSandglass(Canvas &c) {
	uint8_t d = c.display;
	int32_t change = gently(ages[d], 13);
	Pen *pens = (Pen *)scratch();		// Not on the stack: it's small
	Pen &pen = pens[0], &from = pens[1];
	pen.trace(shapes[d], 67, 112, 272, 262);
	from.trace(flipFrom[d], 67, 112, 272, 262);
	if (from.n && pen.n) {
		for (uint8_t i = 0; i < pen.n; i++) {
			pen.x[i] = from.x[i] + (pen.x[i] - from.x[i]) * change / 256;
			pen.y[i] = from.y[i] + (pen.y[i] - from.y[i]) * change / 256;
		}
	}
	// Full after a change, and half of it gone at the next one, if that takes as long as the last time
	int32_t run = within((int32_t)(since[d] * 256 / most(lives[d], 1)), 0, 256);
	int32_t gone = change < 256 ? 128 * (256 - change) / 256 : run / 2;
	const int16_t TOP = 18, FOOT = 204;
	int32_t level = TOP * 8 + (FOOT - TOP) * gone / 32;
	uint8_t foot = pen.foot();
	int16_t spoutX = pen.n ? pen.x[foot] : 0, spoutY = pen.n ? pen.y[foot] / 8 + 12 : HEIGHT;
	int16_t heap = 4 + gone * 17 / 128;
	Pen &inner = pens[2] = pen;
	pen.thick(108);
	inner.thick(86);
	Cover glass;

	for (int16_t y = 0; y < HEIGHT; y++) {
		c.fill(y < 200 ? 2 + y / 25 : 10 + (y - 200) / 5);
		glass.clear();
		c.cover.clear();
		pen.row(y, glass);
		inner.row(y, c.cover);
		for (int16_t x = 0; x < WIDTH; x++) {
			if (!glass.at[x]) {
				continue;
			}
			uint8_t in = c.cover.at[x];
			// The sand sinks most in the middle
			int32_t surface = level + 40 - least(size(x - 67), 40), deep = y * 8 - surface;
			uint16_t inside = colors[13];
			if (deep > 0) {
				uint32_t grain = chance(x, y + (deep < 56 ? frame / 2 : 0));
				int32_t shade = 80 + (int32_t)(grain % 34) - (x - 67) / 4 + (deep < 24 ? 22 : 0);
				inside = colors[within(shade, 64, 128)];
			}
			// Light on the edge of the glass, more from the left
			uint16_t rim = colors[within(46 + (67 - x) / 6 + (120 - y) / 24, 34, 63)];
			uint16_t v = in == 255 ? inside : blend(rim, inside, in >> 5);
			c.pixels[x] = glass.at[x] == 255 ? v : blend(c.pixels[x], v, glass.at[x] >> 5);
		}
		// It runs out at the bottom, onto a heap
		int16_t up = HEIGHT - 3 - y;
		if (pen.n && y > spoutY && up >= 0) {
			for (int8_t i = -1; i < 2; i++) {
				if (chance((y - frame * 7) & 0xffff, i + 5) % 5 < 3) {
					c.dot(spoutX / 8 + i, 96 + chance(y, i + 9) % 30);
				}
			}
		}
		if (up >= 0 && up < heap) {
			int32_t half = (heap - up) * 3 * 8;
			for (int16_t x = most((spoutX - half) / 8, 0); x < least((spoutX + half) / 8, WIDTH); x++) {
				c.dot(x, 74 + chance(x, y) % 38);
			}
		}
		c.put(y);
	}
}

// ---- A shoal of fish ----

static const uint8_t FISH = 64;

void LiveClock::stepShoal(uint8_t d) {
	const uint8_t (*points)[2] = pointsOf(shapes[d]);
	for (uint8_t i = 0; i < FISH; i++) {
		Particle &p = particles[d][i];
		p.phase += 9 + (p.pace & 7);
		int32_t tx, ty;
		if (points == nullptr) {
			tx = (int32_t)((i * 37 + frame) % 170 - 20) * UNIT;
			ty = (60 + i * 53 % 150) * UNIT;
		} else {
			// To and fro along the strokes, all in the same stream
			uint16_t along = (uint16_t)(p.at + frame * 34);
			uint32_t at = (along < 32768 ? along * 2 : (65535 - along) * 2) * (uint32_t)(POINTS - 1);
			uint8_t n = at >> 16;
			int32_t part = (at & 0xffff) >> 8;
			int16_t dx = points[n + 1][0] - points[n][0], dy = points[n + 1][1] - points[n][1];
			if (size(dx) + size(dy) > 14) {
				dx = dy = 0;
			}
			tx = points[n][0] * UNIT + dx * part * UNIT / 256 + wave(p.phase) / 6 + ((i % 3) - 1) * 110;
			ty = points[n][1] * UNIT + dy * part * UNIT / 256 + wave(p.phase + 64) / 6 + ((i / 3 % 3) - 1) * 100;
		}
		int32_t pull = ages[d] < 4 ? 0 : ages[d] < 14 ? 5 : 4;
		p.vx = (p.vx * 10 + (tx - p.x) * pull) / 16;
		p.vy = (p.vy * 10 + (ty - p.y) * pull) / 16;
		p.x += p.vx;
		p.y += p.vy;
	}
}

void LiveClock::drawShoal(Canvas &c) {
	uint8_t d = c.display;
	const Particle *fish = particles[d];
	uint8_t bubble = d * 31;
	for (int16_t y = 0; y < HEIGHT; y++) {
		// Deep below, with light from above in slanting shafts
		int32_t depth = 100 - y * 92 / HEIGHT;
		for (int16_t x = 0; x < WIDTH; x++) {
			int32_t shaft = wave((uint8_t)((x + d * WIDTH) * 2 + y)) + wave((uint8_t)((x + d * WIDTH) * 5 + y * 2 + 40)) / 2;
			int32_t v = depth * (60 - clarity / 4) / 100 + (shaft > 0 ? shaft * (HEIGHT - y) / 4600 : 0) + (chance(x & 1, y & 1) & 1);
			c.pixels[x] = colors[within(v, 0, 119)];
		}
		for (uint8_t i = 0; i < 5; i++) {
			int16_t by = HEIGHT + 10 - (frame * (2 + i % 3) / 2 + i * 57 + bubble) % (HEIGHT + 20);
			if (size(y - by) < 4) {
				int16_t bx = 12 + (i * 47 + bubble) % 110 + wave((uint8_t)(by * 3)) / 64;
				c.disc(bx * 8, by * 8, 16 + i * 3, y, 126);
				c.disc(bx * 8 - 5, by * 8 - 5, 7, y, 180);
			}
		}
		for (uint8_t i = 0; i < FISH; i++) {
			int32_t fx = fish[i].x / 4, fy = fish[i].y / 4, dy = y * 8 + 4 - fy;
			if (size(dy) > 54) {
				continue;
			}
			// It points where it goes; its tail beats
			int32_t speed = most(size(fish[i].vx), 1), slope = within((int32_t)fish[i].vy * 128 / (speed + 20), -150, 150);
			int32_t way = fish[i].vx < 0 ? -1 : 1, beat = wave(fish[i].phase * 5) / 24;
			uint8_t hue = i % 5 == 0 ? 2 : i % 7 == 0 ? 0 : 1;
			for (int32_t back = 40; back >= 0; back -= 40) {		// The tail, then the body
				int32_t cx = fx - way * back * 5 / 4, cy = fy - (back * slope / 128) + (back ? beat : 0), ry = back ? 18 : 28, rx = back ? 22 : 54;
				int32_t at = y * 8 + 4 - cy, tilt = at * slope * way / 200;
				if (size(at) < ry) {
					int32_t half = rx * rootOf(ry * ry - at * at) / ry;
					if (back) {
						half = rx * size(at) / ry / 2 + 5;
					}
					c.span(cx + tilt - half, cx + tilt + half, brightOf(hue, back ? 2 : at < -6 ? 4 : at < 10 ? 3 : 1));
					if (!back && i % 3 == 1) {
						c.span(cx + tilt + way * 4 - 7, cx + tilt + way * 4 + 7, 199);		// A white band
					}
					if (!back && at > -14 && at < 0) {
						c.span(cx + tilt + way * 30 - 5, cx + tilt + way * 30 + 5, 0);
					}
				}
			}
		}
		c.put(y);
	}
}

// ---- A black hole that swallows the digit and lets go of the next one ----

void LiveClock::drawBlackhole(Canvas &c) {
	uint8_t d = c.display, t = ages[d];
	const uint8_t IN = 8, OUT = 17;
	const int32_t CX = 67 * 8, CY = 126 * 8;
	Pen *pens = (Pen *)scratch();		// Not on the stack: it's small
	Pen &pen = pens[0];
	bool in = t < IN && pointsOf(flipFrom[d]) != nullptr;
	pen.trace(in ? flipFrom[d] : shapes[d], 67, 126, 262, 262);
	int32_t left = in ? 256 - gently(t, IN) : gently(t < IN ? 0 : t - IN, OUT - IN);		// How much of it is out
	if (left < 256) {
		for (uint8_t i = 0; i < pen.n; i++) {
			int32_t x = pen.x[i] - CX, y = pen.y[i] - CY, r = (size(x) + size(y)) / 16;
			int32_t gone = 256 - left, turn = gone * (180 - least(r, 100)) / 256 * (in ? 1 : -1);
			int32_t s = wave((uint8_t)turn), k = wave((uint8_t)(turn + 64)), much = left * left / 256;
			pen.x[i] = CX + (x * k - y * s) / 256 * much / 256;
			pen.y[i] = CY + (x * s + y * k) / 256 * much / 256;
		}
	}
	pen.thick(20 + 26 * left / 256);
	Pen &core = pens[1] = pen;
	core.thick(8 + 20 * left / 256);
	int32_t hole = 90 + (256 - left) * 70 / 256;

	for (int16_t y = 0; y < HEIGHT; y++) {
		c.fill(2 + size(120 - y) / 16);
		for (uint8_t i = 0; i < 26; i++) {
			uint32_t s = chance(i, d + 7);
			if ((int16_t)(s % HEIGHT) == y) {
				int32_t v = 150 + wave((uint8_t)(frame * (1 + i % 3) + i * 40)) / 8;
				c.dot(s / 256 % WIDTH, within(v - clarity / 4, 20, 190), 5);
			}
		}
		// The disc: rings seen from the side, that go round
		int32_t dy = (y * 8 + 4 - CY) * 3;
		if (size(dy) < 520) {
			for (int16_t x = 0; x < WIDTH; x++) {
				int32_t dx = x * 8 + 4 - CX, far = most(size(dx), size(dy)), near = least(size(dx), size(dy)), r = most(far + near / 8, far * 7 / 8 + near / 2);
				if (r > hole && r < 520) {
					int32_t v = (520 - r) * 76 / 430 + wave((uint8_t)(r / 3 - frame * 5 + dx * dy / (r * r / 90 + 1))) / 13 - dx / 26;
					v = v * (130 - clarity / 2 + (256 - left) / 3) / 200 - 6;
					if (v > 2) {
						c.pixels[x] = colors[40 + within(v, 0, 99)];
					}
				}
			}
		}
		c.disc(CX, CY, hole * 2 / 3, y, 0);
		c.cover.clear();
		pen.row(y, c.cover);
		c.paint(158, 6);
		c.cover.clear();
		core.row(y, c.cover);
		c.paint(196);
		c.put(y);
	}
}

// ---- A cat that can't leave things on a shelf ----

void LiveClock::drawCat(Canvas &c) {
	uint8_t d = c.display, t = ages[d];
	const int16_t SHELF = 208;
	bool old = t < 9 && pointsOf(flipFrom[d]) != nullptr;
	Pen *pens = (Pen *)scratch();		// Not on the stack: it's small
	Pen &pen = pens[0], &next = pens[1];
	pen.trace(flipFrom[d], 46, 142, 184, 206);
	next.trace(shapes[d], 46, 142, 184, 206);
	if (old && t > 2) {		// Off it goes, turning over
		int32_t k = t - 2, turn = k * 9, s = wave((uint8_t)-turn), co = wave((uint8_t)(64 - turn));
		for (uint8_t i = 0; i < pen.n; i++) {
			int32_t x = pen.x[i] - 46 * 8, y = pen.y[i] - 142 * 8;
			pen.x[i] = 46 * 8 + (x * co - y * s) / 256 - k * 50;
			pen.y[i] = 142 * 8 + (x * s + y * co) / 256 + k * k * 44 - k * 40;
		}
	}
	// The next one falls down, and bounces a little
	int32_t fall = t < 6 ? 2000 : t < 12 ? (12 - t) * (12 - t) * 44 : t < 18 ? (t - 12) * (18 - t) * 7 : 0;
	Pen &light = pens[2] = pen, &nextLight = pens[3] = next;
	pen.thick(76);
	next.thick(76);
	light.thick(52);
	nextLight.thick(52);
	int32_t paw = t < 3 ? t * 128 : t < 7 ? (7 - t) * 64 : 0;		// 0 to 256: how far it reaches
	bool shut = (frame + d * 37) % 90 < 4 && t > 18;
	int32_t look = t < 9 ? -2 : wave((uint8_t)(frame / 2 + d * 60)) / 90;
	int32_t head = 107 * 8 - paw / 12, breath = wave((uint8_t)(frame * 2 + d * 50)) / 100;

	for (int16_t y = 0; y < HEIGHT; y++) {
		c.fill(58 - y * 56 / HEIGHT * (100 + clarity / 2) / 150);
		if (y < 100) {
			c.disc(98 * 8, 58 * 8, 42 * 8, y, 80);
			c.disc(98 * 8, 58 * 8, 40 * 8, y, 92);
			c.disc(84 * 8, 44 * 8, 7 * 8, y, 78);
			c.disc(108 * 8, 72 * 8, 5 * 8, y, 80);
		}
		if (y >= SHELF) {
			for (int16_t x = 0; x < WIDTH; x++) {
				c.pixels[x] = colors[y < SHELF + 3 ? 146 : 124 + (chance((x + d * WIDTH) / 40, y / 3) % 12) + (y > SHELF + 14 ? -4 : 6)];
			}
		}

		// The cat: its tail over the edge, body, head with ears, and the paw in front
		int16_t tail = y - 196;
		if (tail > 0 && tail < 40) {
			int32_t x = 124 * 8 + wave((uint8_t)(tail * 4 + frame * 3)) * tail / 130;
			c.span(x - 34 + tail / 4, x + 34 - tail / 4, 104);
		}
		c.oval(109 * 8, 176 * 8, 28 * 8, 46 * 8 + breath, y < SHELF + 1 ? y : -100, 103);
		c.disc(head, 122 * 8 + breath, 21 * 8, y, 105);
		for (int8_t side = -1; side < 2; side += 2) {
			int16_t up = 116 - y;
			if (up > 0 && up < 24) {
				int32_t x = head + side * (13 * 8 + up * 3), half = (24 - up) * 4;
				c.span(x - half, x + half, 105);
				if (up < 17) {
					c.span(x - half / 2, x + half / 2, 116);
				}
			}
			int32_t ex = head + side * 9 * 8 - 10, ey = 121 * 8 + breath;
			if (shut) {
				c.oval(ex, ey, 34, 6, y, 118);
			} else {
				c.oval(ex, ey, 36, 40, y, brightOf(2, 4));
				c.oval(ex + look * 5, ey, t < 9 ? 20 : 10, 34, y, 100);
				c.disc(ex + look * 5 - 6, ey - 14, 7, y, 98);
			}
		}
		c.oval(head - 8, 132 * 8 + breath, 14, 9, y, brightOf(7, 3));

		c.cover.clear();
		if (old) {
			pen.row(y, c.cover);
			c.paint(158);
			c.cover.clear();
			light.row(y, c.cover, -10, -12);
			c.paint(186);
		}
		if (t >= 6 || !old) {
			c.cover.clear();
			next.row(y, c.cover, 0, old || t < 18 ? -fall : 0);
			c.paint(158);
			c.cover.clear();
			nextLight.row(y, c.cover, -10, -12 - (old || t < 18 ? fall : 0));
			c.paint(186);
		}
		if (paw > 0) {
			int32_t reach = 98 * 8 - paw * 40 / 32;		// A leg from its shoulder, with toes
			for (uint8_t i = 0; i <= 10; i++) {
				int32_t lx = 106 * 8 + (reach - 106 * 8) * i / 10, ly = 170 * 8 - i * 16;
				c.disc(lx, ly, i == 10 ? 76 : 58, y, 107);
			}
			for (int8_t i = -1; i < 2; i++) {
				c.oval(reach - 58, 150 * 8 + i * 40 + 8, 22, 9, y, 119);
			}
		}
		c.put(y);
	}
}

// ---- A garden of raked sand ----

void LiveClock::drawZen(Canvas &c) {
	uint8_t d = c.display, t = ages[d];
	const uint8_t FLAT = 5, DONE = 12;		// It's raked flat, and then around the new digit
	char glyph = t < FLAT ? flipFrom[d] : shapes[d];
	if (flipDrawn[d] != glyph || !masked[d]) {
		flipDrawn[d] = glyph;
		bendWire(d, glyph);
	}
	const uint8_t *wire = wireOf(d);
	int16_t front = t < FLAT ? (t + 1) * (HEIGHT + 20) / FLAT : t < DONE ? (t - FLAT + 1) * (HEIGHT + 20) / (DONE - FLAT) : HEIGHT + 40;
	for (int16_t y = 0; y < HEIGHT; y++) {
		bool drawn = t < FLAT ? y > front : y < front;
		int16_t r = y >> 1, above = r > 0 ? -WIRE_COLUMNS : 0, below = r + 1 < WIRE_ROWS ? WIRE_COLUMNS : 0;
		for (int16_t x = 0; x < WIDTH; x++) {
			int32_t at = r * WIRE_COLUMNS + (x >> 1), grain = (int32_t)(chance(x + d * WIDTH, y) % 11) - 5;
			int16_t left = x > 1 ? -1 : 0, right = x < WIDTH - 2 ? 1 : 0;
			int32_t beside = x & 1 ? right : 0, under = y & 1 ? below : 0;
			int32_t away = (wire[at] + wire[at + beside] + wire[at + under] + wire[at + beside + under]) >> 2;
			int32_t shade;
			if (drawn && away < 24) {		// Dark pebbles where the digit is
				uint32_t stone = chance((x + (y / 6 & 1) * 4) / 8 + d * 50, y / 6);
				int32_t px = (x + (y / 6 & 1) * 4) % 8 - 4, py = y % 6 - 3;
				shade = 140 + (int32_t)(stone % 14) - (px + py * 2) * 3 - (away > 18 ? 8 : 0) - (px == 3 || py == 2 ? 10 : 0);
				c.pixels[x] = colors[within(shade, 128, 176)];
				continue;
			}
			// Ridges all around it, seen by how they slope to the light, and straight ones further off
			int32_t phase, slope;
			if (drawn && away < 104) {
				phase = away * 10;
				slope = (wire[at + right] - wire[at + left]) + (wire[at + below] - wire[at + above]);
				slope = within(slope * 5, -90, 90);
			} else {
				phase = y * 40 + wave((uint8_t)((x + d * WIDTH) / 2)) / 12;
				slope = 80;
			}
			shade = 66 + wave((uint8_t)phase) * slope / 520 + grain;
			if (drawn && away < 32) {
				shade -= 24;
			}
			c.pixels[x] = colors[within(shade, 0, 127)];
		}
		// Stones with moss, on some of them
		if (d % 2 == 0) {
			int32_t sx = (d == 2 ? 118 : 16) * 8, sy = (d == 0 ? 216 : 24) * 8;
			c.oval(sx + 14, sy + 22, 15 * 8, 11 * 8, y, 20);
			c.oval(sx, sy, 14 * 8, 11 * 8, y, 146);
			c.oval(sx - 18, sy - 20, 9 * 8, 6 * 8, y, 164);
			c.oval(sx + 20, sy + 34, 9 * 8, 5 * 8, y, 188);
		}
		// The rake
		int16_t tooth = y - front;
		if (t < DONE && tooth > -8 && tooth < 7) {
			for (int16_t x = 4; x < WIDTH - 4; x++) {
				if (tooth < -2 || x % 7 < 2) {
					c.pixels[x] = colors[tooth < -5 ? 176 : tooth < -2 ? 160 : 140];
				}
			}
		}
		c.put(y);
	}
}

// ---- Pins that stand out ----

static const uint8_t PIN_COLUMNS = 14, PIN_ROWS = 25, PIN = 10;

void LiveClock::stepPins(uint8_t d) {
	uint8_t *high = (uint8_t *)scratch() + d * PIN_COLUMNS * PIN_ROWS;
	const uint8_t (*points)[2] = pointsOf(shapes[d]);
	for (uint8_t row = 0; row < PIN_ROWS; row++) {
		for (uint8_t column = 0; column < PIN_COLUMNS; column++, high++) {
			int16_t x = column * PIN + (row & 1 ? 5 : 0), y = row * PIN;
			int32_t to = 34 + wave((uint8_t)(x + d * WIDTH + y - frame * 2)) * (110 - clarity) / 1500;
			// A wave from the middle lifts them all, and leaves them as they have to be
			int32_t ring = (size(x - 67) + size(y - 120)) / 12 - ages[d] * 2;
			if (ages[d] < 13 && size(ring) < 3) {
				to = 150;
			} else if (ring < 0 || ages[d] > 12) {
				for (uint8_t p = 0; points != nullptr && p < POINTS; p++) {
					int32_t dx = points[p][0] - x, dy = points[p][1] - y;
					if (dx * dx + dy * dy < 74) {
						to = 236;
						break;
					}
				}
			} else {
				to = *high;
			}
			*high += (to - *high) / 2;
		}
	}
}

void LiveClock::drawPins(Canvas &c) {
	const uint8_t *high = (uint8_t *)scratch() + c.display * PIN_COLUMNS * PIN_ROWS;
	for (int16_t y = 0; y < HEIGHT; y++) {
		c.fill(6);
		int16_t first = most((y - 7) / PIN, 0), last = least((y + 8) / PIN, PIN_ROWS - 1);
		for (int16_t row = first; row <= last; row++) {
			for (uint8_t column = 0; column < PIN_COLUMNS; column++) {
				int32_t h = high[row * PIN_COLUMNS + column] / 8 * 8, lift = h / 9;		// Towards us is up and to the left
				int32_t x = column * PIN * 8 + (row & 1 ? 40 : 0), py = row * PIN * 8;
				if (h > 90) {		// Its shadow, and its side
					c.disc(x + 22, py + 26, 34, y, 0);
					c.disc(x - lift / 2, py - lift / 2, 32, y, 40);
				}
				int32_t r = 32 + h / 24;
				c.disc(x - lift, py - lift, r, y, 30 + h * 116 / 256);
				c.disc(x - lift - 6, py - lift - 7, r * 5 / 8, y, 46 + h * 138 / 256);
				if (h > 150) {
					c.disc(x - lift - 12, py - lift - 13, 9, y, 199);
				}
			}
		}
		c.put(y);
	}
}

// A digit of 8 x 12 dots
static const uint8_t blockDots[13][12] = {
	{ 0x3c, 0x66, 0xc3, 0xc7, 0xcf, 0xdb, 0xf3, 0xe3, 0xc3, 0xc3, 0x66, 0x3c }, { 0x18, 0x38, 0x78, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x7e },
	{ 0x3c, 0x66, 0xc3, 0x03, 0x03, 0x06, 0x0c, 0x18, 0x30, 0x60, 0xc0, 0xff }, { 0x7e, 0xc3, 0x03, 0x03, 0x06, 0x3c, 0x06, 0x03, 0x03, 0x03, 0xc3, 0x7e },
	{ 0x06, 0x0e, 0x1e, 0x36, 0x66, 0xc6, 0xc6, 0xff, 0x06, 0x06, 0x06, 0x06 }, { 0xff, 0xc0, 0xc0, 0xc0, 0xfc, 0x06, 0x03, 0x03, 0x03, 0x03, 0xc6, 0x7c },
	{ 0x1e, 0x30, 0x60, 0xc0, 0xdc, 0xe6, 0xc3, 0xc3, 0xc3, 0xc3, 0x66, 0x3c }, { 0xff, 0x03, 0x03, 0x06, 0x06, 0x0c, 0x0c, 0x18, 0x18, 0x30, 0x30, 0x30 },
	{ 0x3c, 0x66, 0xc3, 0xc3, 0x66, 0x3c, 0x66, 0xc3, 0xc3, 0xc3, 0x66, 0x3c }, { 0x3c, 0x66, 0xc3, 0xc3, 0xc3, 0xc3, 0x67, 0x3b, 0x03, 0x06, 0x0c, 0x78 },
	{ 0x00, 0x00, 0x18, 0x3c, 0x18, 0x00, 0x00, 0x00, 0x18, 0x3c, 0x18, 0x00 }, { 0x18, 0x3c, 0x66, 0xc3, 0xc3, 0xc3, 0xff, 0xc3, 0xc3, 0xc3, 0xc3, 0xc3 },
	{ 0xfc, 0xc6, 0xc3, 0xc3, 0xc6, 0xfc, 0xc0, 0xc0, 0xc0, 0xc0, 0xc0, 0xc0 },
};
static uint8_t blockDotsOf(char glyph, int8_t row) {
	int8_t n = glyph >= '0' && glyph <= ':' ? glyph - '0' : glyph == 'a' ? 11 : glyph == 'p' ? 12 : -1;
	return n < 0 || row < 0 || row > 11 ? 0 : blockDots[n][row];
}

// ---- Blocks that fall into place ----

void LiveClock::drawBlocks(Canvas &c) {
	uint8_t d = c.display, t = ages[d];
	const uint8_t SIDE = 13, LEFT = 9, FLOOR = 214, CLEARS = 5;
	const int16_t TOP = FLOOR - 12 * SIDE;
	bool old = t < CLEARS && flipFrom[d] != NONE;
	char glyph = old ? flipFrom[d] : shapes[d];
	for (int16_t y = 0; y < HEIGHT; y++) {
		bool line = (y - TOP + SIDE * 8) % SIDE == 0;
		for (int16_t x = 0; x < WIDTH; x++) {
			c.pixels[x] = colors[line || (x - LEFT + SIDE) % SIDE == 0 ? 14 : 4];
		}
		auto block = [&](int16_t x, int16_t top, uint8_t hue, bool flash) {
			int16_t in = y - top;
			if (in < 1 || in >= SIDE) {
				return;
			}
			for (int16_t i = 1; i < SIDE; i++) {
				uint8_t shade = in < 3 || i < 3 ? 5 : in > SIDE - 3 || i > SIDE - 3 ? 1 : 3;
				c.dot(x + i, flash ? 199 : brightOf(hue, shade));
			}
		};
		if (y >= FLOOR) {		// What's left of earlier games
			for (uint8_t column = 0; column < 11; column++) {
				for (uint8_t row = 0; row < 2; row++) {
					if (chance(column + d * 11, row) % 5) {
						block(LEFT - SIDE + column * SIDE, FLOOR + row * SIDE, chance(column / 2 + d * 9, row + 3) % 8, false);
					}
				}
			}
		} else {
			for (int8_t row = 0; row < 12; row++) {
				uint8_t bits = blockDotsOf(glyph, row);
				if (old) {		// Full rows flash and go, from the sides to the middle
					uint8_t gone = t * 2 > 2 ? t * 2 - 2 : 0;
					bits &= 0xff >> gone & 0xff << gone;
				}
				for (uint8_t column = 0; bits && column < 8; column++) {
					if (!(bits >> (7 - column) & 1)) {
						continue;
					}
					// The lowest come first, and pieces of two by two together
					int16_t due = CLEARS + 1 + (11 - row) / 2 * 3 / 2 + chance(column / 2, row / 2 + d) % 3, up = old ? 0 : most(due + 3 - t, 0);
					int16_t top = TOP + row * SIDE - up * 34;
					block(LEFT + column * SIDE, top, chance(column / 2 + shapes[d], row / 2) % 8, old && t < 3);
				}
			}
		}
		c.put(y);
	}
}

// ---- Wet paint ----

void LiveClock::drawPaint(Canvas &c) {
	uint8_t d = c.display, t = ages[d];
	const uint8_t ROLLED = 6, PAINTED = 15;
	int16_t front = t < ROLLED ? (t + 1) * (HEIGHT + 24) / ROLLED : HEIGHT + 40;
	bool first = flipFrom[d] == NONE;
	Pen *pens = (Pen *)scratch();		// Not on the stack: it's small
	Pen &pen = pens[0], &before = pens[1];
	pen.trace(shapes[d], 67, 118, 262, 256);
	before.trace(flipFrom[d], 67, 118, 262, 256);
	pen.thick(80);
	before.thick(80);
	uint8_t done = t < ROLLED ? 0 : t < PAINTED ? (t - ROLLED + 1) * POINTS / (PAINTED - ROLLED) : POINTS;
	uint8_t wall = hues[d], oldWall = hueFrom[d];
	int32_t wet = least(since[d], 400);

	for (int16_t y = 0; y < HEIGHT; y++) {
		bool rolled = y < front;
		for (int16_t x = 0; x < WIDTH; x++) {		// Plaster, with the stripes of the roller
			uint32_t rough = chance(x / 3, y / 5);
			uint8_t hue = rolled || first ? wall : oldWall;
			c.pixels[x] = colors[brightOf(hue, 2)];
			if (rough % 7 == 0 || x % 45 == 44) {
				c.dot(x, brightOf(hue, rough % 14 == 0 ? 3 : 1), 2);
			}
		}
		bool now = rolled && done > 0;
		const Pen &shown = rolled ? pen : before;
		if (now || (!rolled && before.n)) {
			c.cover.clear();
			shown.row(y, c.cover, 0, 0, 0, now ? done : POINTS);
			// Drips from some of the lowest places, that get longer
			for (uint8_t i = 0; i < 7; i++) {
				uint8_t p = (i * 14 + 5 + shapes[d] * 3) % POINTS;
				int32_t length = now ? least((wet - 8 - i * 7) * (3 + i % 4) / 2, 130 + (i * 53) % 230) : 200;
				int32_t down = y * 8 - shown.y[p];
				if (shown.n && p < (now ? done : POINTS) && down > 0 && length > 0 && down < length + 60) {
					int32_t half = down < length + 34 ? 17 : 24;
					c.cover.run(shown.x[p] - half, shown.x[p] + half);
				}
			}
			c.paint(0, 3);		// It's thick: a dark edge below
			c.cover.clear();
			shown.row(y, c.cover, 0, -8, 0, now ? done : POINTS);
			for (uint8_t i = 0; i < 7; i++) {
				uint8_t p = (i * 14 + 5 + shapes[d] * 3) % POINTS;
				int32_t length = now ? least((wet - 8 - i * 7) * (3 + i % 4) / 2, 130 + (i * 53) % 230) : 200;
				int32_t down = y * 8 - shown.y[p];
				if (shown.n && p < (now ? done : POINTS) && down > 0 && length > 0 && down < length + 48) {
					c.cover.run(shown.x[p] - 14, shown.x[p] + 14);
				}
			}
			c.paint(rolled ? 199 : 196);
		}
		// The roller, and then the brush
		int16_t at = y - front;
		if (t < ROLLED && at > -11 && at < 11) {
			for (int16_t x = 6; x < WIDTH - 6; x++) {
				c.dot(x, brightOf(wall, within(4 - size(at + 4) / 3, 0, 5)));
			}
			if (at > -2 && at < 2) {
				c.span(0, 7 * 8, 90);
			}
		}
		if (t >= ROLLED && t < PAINTED && done > 0 && pen.n) {
			int32_t bx = pen.x[least(done, POINTS) - 1], by = pen.y[least(done, POINTS) - 1], up = y * 8 - by;
			if (up > -10 && up < 90) {
				c.span(bx + up / 2 - 60, bx + up / 2 + 60, up < 40 ? 180 : 70);
			} else if (up >= 90 && up < 420) {
				c.span(bx + up / 2 - 26, bx + up / 2 + 26, brightOf(1, 2));
			}
		}
		c.put(y);
	}
}

// ---- A city at night ----

static const uint8_t PANE_COLUMNS = 12, PANE_ROWS = 22, PANE_WIDE = 10, PANE_HIGH = 9;

void LiveClock::stepSkyline(uint8_t d) {
	uint8_t *lit = (uint8_t *)scratch() + d * PANE_COLUMNS * PANE_ROWS;
	const uint8_t (*points)[2] = pointsOf(shapes[d]);
	for (uint8_t n = 0; n < (ages[d] < 16 ? 60 : 2); n++) {		// Someone goes home, or stays late
		uint8_t column = random(PANE_COLUMNS), row = random(PANE_ROWS);
		int16_t x = 8 + column * PANE_WIDE + 5, y = 34 + row * PANE_HIGH + 4;
		bool in = false;
		for (uint8_t p = 0; points != nullptr && p < POINTS && !in; p++) {
			int32_t dx = points[p][0] - x, dy = points[p][1] - y;
			in = dx * dx + dy * dy < 84;
		}
		lit[row * PANE_COLUMNS + column] = in ? 128 + random(28) : random(100) < 12u - clarity / 10 ? 1 + random(3) : 0;
	}
	if (ages[d] >= 16 && ages[d] < 19) {		// Nobody is forgotten
		for (uint8_t row = 0; row < PANE_ROWS; row++) {
			for (uint8_t column = 0; column < PANE_COLUMNS; column++) {
				int16_t x = 8 + column * PANE_WIDE + 5, y = 34 + row * PANE_HIGH + 4;
				bool in = false;
				for (uint8_t p = 0; points != nullptr && p < POINTS && !in; p++) {
					int32_t dx = points[p][0] - x, dy = points[p][1] - y;
					in = dx * dx + dy * dy < 84;
				}
				uint8_t &v = lit[row * PANE_COLUMNS + column];
				v = in ? (v > 100 ? v : 140) : v > 100 ? 0 : v;
			}
		}
	}
}

void LiveClock::drawSkyline(Canvas &c) {
	uint8_t d = c.display;
	const uint8_t *lit = (uint8_t *)scratch() + d * PANE_COLUMNS * PANE_ROWS;
	int16_t roof = 28, plane = (int16_t)(frame * 2 % 1500) - d * WIDTH - 100;
	for (int16_t y = 0; y < HEIGHT; y++) {
		c.fill(least(4 + y / 5, 59));
		if (y < roof + 40) {
			if (d == 1) {
				c.disc(116 * 8, 13 * 8, 9 * 8, y, 152);
				c.disc(112 * 8, 11 * 8, 8 * 8, y, 6);
			}
			for (uint8_t i = 0; i < 9; i++) {
				uint32_t s = chance(i, d + 40);
				if ((int16_t)(s % 26) == y) {
					c.dot(s / 64 % WIDTH, 190, 5);
				}
			}
			if (size(y - 14) < 2) {		// A plane with its lights
				c.span(plane * 8, plane * 8 + 9 * 8, 70);
				if (frame % 24 < 5) {
					c.span(plane * 8 - 12, plane * 8 + 4, brightOf(0, 4));
				}
				c.span(plane * 8 + 9 * 8, plane * 8 + 10 * 8, 158);
			}
		}
		if (y >= roof - 12 && y < roof && (d & 1) == 0) {		// A mast, with a light for that plane
			c.span(67 * 8 - 6, 67 * 8 + 6, 70);
			if (y < roof - 9) {
				c.disc(67 * 8, (roof - 11) * 8, 20, y, frame % 50 < 25 ? brightOf(0, 4) : brightOf(0, 0));
			}
		}
		if (y >= roof) {
			for (int16_t x = 4; x < WIDTH - 4; x++) {
				c.pixels[x] = colors[least(66 + (x < 8 ? 14 : x > WIDTH - 9 ? -4 : 0) + (y < roof + 3 ? 22 : 0) + (chance(x / 10, y / 9 + d * 30) % 3), 99)];
			}
			int16_t row = (y - 34) / PANE_HIGH, in = (y - 34) % PANE_HIGH;
			if (y >= 34 && row < PANE_ROWS && in > 0 && in < PANE_HIGH - 1) {
				for (uint8_t column = 0; column < PANE_COLUMNS; column++) {
					uint8_t v = lit[row * PANE_COLUMNS + column];
					uint32_t home = chance(column + d * 20, row);
					for (int16_t i = 1; i < PANE_WIDE - 1; i++) {
						uint8_t shade = v > 100 ? v - in + (home % 5 == 0 && i > 5 && in > 3 ? -22 : 0) : v > 0 ? 168 + v * 5 - in : 160 + home % 5 + (in < 3 ? 5 : 0);
						c.dot(8 + column * PANE_WIDE + i, shade);
					}
				}
			}
			if (y > 233) {		// Cars
				for (int16_t x = 0; x < WIDTH; x++) {
					int32_t along = x + d * WIDTH, right = (along - frame * 3) & 63, back = (along + frame * 2) % 90;
					c.pixels[x] = colors[y > 236 && right < 5 ? 156 : y < 237 && back < 4 ? brightOf(0, 3) : 62];
				}
			}
		}
		c.put(y);
	}
}

// ---- Jelly on a plate ----

void LiveClock::drawJelly(Canvas &c) {
	uint8_t d = c.display, t = ages[d];
	const int16_t PLATE = 214;
	const uint8_t FLAT = 4, LANDS = 9;
	bool old = t < FLAT && pointsOf(flipFrom[d]) != nullptr;
	Pen *pens = (Pen *)scratch();		// Not on the stack: it's small
	Pen &pen = pens[0];
	pen.trace(old ? flipFrom[d] : shapes[d], 67, 128, 262, 250);
	uint8_t hue = old ? hueFrom[d] : hues[d];
	// It's squashed, or falls, or wobbles for a while and then only a little
	int32_t tall = 256, up = 0, lean = 0;
	if (old) {
		tall = 256 - (t + 1) * 54;
	} else if (t < LANDS) {
		up = (LANDS - t) * (LANDS - t) * 100;
		tall = 276;
	} else {
		int32_t k = least(t - LANDS, 60), much = 74 * 24 / (24 + k * 5);
		tall = 256 - wave((uint8_t)(k * 26 + 40)) * much / 256;
		lean = wave((uint8_t)(k * 19)) * much / 330;
		if (k > 30) {
			tall += wave((uint8_t)(frame * 7 + d * 40)) / 50;
			lean += wave((uint8_t)(frame * 5 + d * 70)) / 40;
		}
	}
	int32_t wide = 256 + (256 - tall) * 2 / 3;
	for (uint8_t i = 0; i < pen.n; i++) {
		int32_t above = (PLATE - 12) * 8 - pen.y[i];
		pen.y[i] = (PLATE - 12) * 8 - above * tall / 256 - up;
		pen.x[i] = 67 * 8 + (pen.x[i] - 67 * 8) * wide / 256 + lean * above / 1400 * above / 256;
	}
	pen.thick(98);
	Pen &body = pens[1] = pen, &shine = pens[2] = pen;
	body.thick(76);
	shine.thick(22);

	for (int16_t y = 0; y < HEIGHT; y++) {
		c.fill(least(y * 60 / HEIGHT, 59));
		if (y > 196) {
			c.oval(67 * 8, 224 * 8, 66 * 8, 13 * 8, y, 66);
			c.oval(67 * 8, 221 * 8, 65 * 8, 12 * 8, y, 96);
			c.oval(67 * 8, 220 * 8, 48 * 8, 7 * 8, y, 84);
			c.oval(67 * 8, 219 * 8, (up > 600 ? 20 : 40) * 8, 5 * 8, y, brightOf(hue, 4));
		}
		c.cover.clear();
		pen.row(y, c.cover);
		c.paint(brightOf(hue, 2), 7);
		c.cover.clear();
		body.row(y, c.cover);
		c.paint(brightOf(hue, 3), 6);
		c.cover.clear();		// Light comes through from behind
		body.row(y, c.cover, 26, 30);
		for (int16_t x = 0; x < WIDTH; x++) {
			if (c.cover.at[x] > 200) {
				c.dot(x, brightOf(hue, 4), 3);
			}
		}
		c.cover.clear();
		shine.row(y, c.cover, -40, -44);
		c.paint(199, 6);
		c.put(y);
	}
}

// ---- Abducted ----

static const int16_t cowLegs[] = { 105, 108, 115, 118 };

void LiveClock::drawUfo(Canvas &c) {
	uint8_t d = c.display, t = ages[d];
	const uint8_t UP = 7, DOWN = 16;
	bool old = t < UP && pointsOf(flipFrom[d]) != nullptr;
	int32_t bob = wave((uint8_t)(frame * 2 + d * 43)), sx = 67 * 8 + wave((uint8_t)(frame + d * 80)) / 12, sy = 27 * 8 + bob / 26;
	bool beam = t < DOWN;
	Pen *pens = (Pen *)scratch();		// Not on the stack: it's small
	Pen &pen = pens[0];
	pen.trace(old ? flipFrom[d] : shapes[d], 67, 144, 244, 214);
	int32_t out = old ? 256 - gently(t, UP) : t < UP ? 0 : gently(t - UP + 1, DOWN - UP);		// 0 is in the saucer
	if (out < 256) {
		for (uint8_t i = 0; i < pen.n; i++) {
			int32_t shake = wave((uint8_t)(i * 9 + frame * 30)) * (256 - out) / 3200;
			pen.x[i] = sx + (pen.x[i] - sx) * out / 256 + shake;
			pen.y[i] = sy + 90 + (pen.y[i] - sy - 90) * out / 256;
		}
	}
	pen.thick(14 + 66 * out / 256);
	Pen &core = pens[1] = pen;
	core.thick(8 + 38 * out / 256);

	for (int16_t y = 0; y < HEIGHT; y++) {
		c.fill(y * 56 / HEIGHT);
		for (uint8_t i = 0; i < 22; i++) {
			uint32_t s = chance(i, d + 90);
			if ((int16_t)(s % 200) == y) {
				c.dot(s / 256 % WIDTH, 126, 3 + (chance(i, frame / 12) & 3));
			}
		}
		for (int16_t x = 0; x < WIDTH && y > 190; x++) {		// Hills, past all displays
			int32_t along = x + d * WIDTH, far = 206 + wave((uint8_t)(along)) / 24 + wave((uint8_t)(along * 3 + 50)) / 60;
			if (y > 222 + wave((uint8_t)(along / 2 + 90)) / 60) {
				c.pixels[x] = colors[72 + chance(x, y) % 4];
			} else if (y > far) {
				c.pixels[x] = colors[64];
			}
		}
		// A cow, or a cactus
		if (d % 3 == 1) {
			c.oval(112 * 8, 222 * 8, 9 * 8, 5 * 8, y, 118);
			c.oval(110 * 8, 221 * 8, 3 * 8, 3 * 8, y, 60);
			c.oval(123 * 8, 217 * 8, 4 * 8, 3 * 8, y, 118);
			if (y > 224 && y < 232) {
				for (int16_t x : cowLegs) {
					c.span(x * 8, x * 8 + 12, 112);
				}
			}
		} else if (d % 3 == 2) {
			if (y > 196 && y < 232) {
				c.span(14 * 8, 20 * 8, brightOf(3, 0));
				if (y > 202 && y < 215) {
					c.span(8 * 8, 11 * 8, brightOf(3, 0));
				}
				if (y > 211 && y < 215) {
					c.span(8 * 8, 16 * 8, brightOf(3, 0));
				}
			}
		}
		if (beam && y * 8 > sy + 40 && y < 232) {
			int32_t half = 12 * 8 + (y * 8 - sy) * 3 / 8;
			for (int16_t x = most((sx - half) / 8, 0); x < least((sx + half) / 8, WIDTH); x++) {
				bool line = ((y + frame * 5) & 15) < 3;
				c.dot(x, line ? 158 : 148, line ? 4 : 2);
			}
		}
		c.cover.clear();
		pen.row(y, c.cover);
		c.paint(162);
		c.cover.clear();
		core.row(y, c.cover);
		c.paint(194);
		// The saucer: a dome with someone in it, the hull, and lights that go round
		c.oval(sx, sy - 40, 17 * 8, 16 * 8, y * 8 < sy ? y : -100, 156);
		if (y * 8 < sy) {
			c.disc(sx, sy - 52, 52, y, brightOf(3, 3));
			c.oval(sx - 20, sy - 56, 14, 18, y, 0);
			c.oval(sx + 20, sy - 56, 14, 18, y, 0);
		}
		c.oval(sx, sy + 8, 47 * 8, 11 * 8, y, 98);
		c.oval(sx - 16, sy - 6, 42 * 8, 7 * 8, y, 114);
		c.oval(sx - 60, sy - 24, 20 * 8, 2 * 8, y, 126);
		for (int8_t i = -3; i < 4; i++) {
			bool on = ((i + 3 + frame / 4) % 4) == 0 || beam;
			c.disc(sx + i * 90, sy + 40 - i * i * 4, 18, y, brightOf(beam ? 3 : 2, on ? 5 : 1));
		}
		c.put(y);
	}
}

// ---- All of them ----

void LiveClock::beginScene() {
	static_assert(sizeof(particles) >= 4 * sizeof(Pen) && sizeof(particles) >= DISPLAYS * PIN_COLUMNS * PIN_ROWS, "Scenes need more memory");
	if (style == SHOAL) {
		for (uint8_t d = 0; d < DISPLAYS; d++) {
			for (uint8_t i = 0; i < FISH; i++) {
				particles[d][i].at = (uint32_t)i * 65536 / FISH;
			}
		}
		return;
	}
	uint8_t *memory = (uint8_t *)scratch();
	for (size_t i = 0; i < sizeof(particles); i++) {
		memory[i] = 0;
	}
}

void LiveClock::changeScene(uint8_t d) {
	// How long this one was there says when the next will go. The first time that's a guess: seconds, tens...
	static const uint16_t guess[DISPLAYS] = { 60000, 60000, 15000, 1500, 250, 25 };
	lives[d] = lives[d] == 0 ? guess[d] : since[d] > 12 ? since[d] : lives[d];
	since[d] = 0;
	ages[d] = 0;
	hueFrom[d] = hues[d];
	hues[d] = (hues[d] + 1 + random(6)) & 7;
	if (style == SHOAL) {		// Something frightened them
		for (uint8_t i = 0; i < FISH; i++) {
			Particle &p = particles[d][i];
			p.vx = (p.x - WIDTH * UNIT / 2) / 7 + (int16_t)random(300) - 150;
			p.vy = (p.y - HEIGHT * UNIT / 2) / 9 + (int16_t)random(300) - 150;
		}
	}
}

void LiveClock::stepScene(uint8_t displays, bool everything) {
	if (style == TERMINAL) {
		stepTerminal();
	}
	for (uint8_t d = 0; d < DISPLAYS; d++) {
		if (glyphs[d] == NONE || !(displays >> d & 1)) {
			continue;
		}
		morph[d] -= morph[d] > 0 ? 1 : 0;
		ages[d] += ages[d] < 255 ? 1 : 0;
		since[d] += since[d] < 65000 ? 1 : 0;
		if (style == SHOAL) {
			stepShoal(d);
		} else if (style == PINART) {
			stepPins(d);
		} else if (style == SKYLINE) {
			stepSkyline(d);
		}
	}
}

void LiveClock::renderScene(uint8_t d, int16_t bottom, Push push, void *context) {
	Canvas c = { *this, d, bottom, push, context, (uint16_t *)(light + (size_t)DISPLAYS * WIRE_CELLS) + d * HEIGHT * Canvas::PIECES, stale[d], {}, {} };
	stale[d] = false;
	switch (style) {
		case TERMINAL: drawTerminal(c); break;
		case SANDGLASS: drawSandglass(c); break;
		case SHOAL: drawShoal(c); break;
		case BLACKHOLE: drawBlackhole(c); break;
		case CAT: drawCat(c); break;
		case ZEN: drawZen(c); break;
		case PINART: drawPins(c); break;
		case BLOCKFALL: drawBlocks(c); break;
		case PAINT: drawPaint(c); break;
		case SKYLINE: drawSkyline(c); break;
		case JELLY: drawJelly(c); break;
		default: drawUfo(c); break;
	}
}
