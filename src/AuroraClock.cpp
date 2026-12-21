#include "AuroraClock.h"
#include "AuroraGlyphs.h"

// Added once a frame, less a sixth of what's there: light evens out at about five times this
static const uint8_t CORE = 24;		// Where a particle is
static const uint8_t HALO = 10;		// Around it
static const uint8_t RAY = 19;		// Above it, at the foot of the ray
static const uint8_t SKY = 17;		// The curtain behind the digits, at its lower edge

uint32_t AuroraClock::random(uint32_t below) {
	seed ^= seed << 13;
	seed ^= seed >> 17;
	seed ^= seed << 5;
	return seed % below;
}

// Roughly a sine, -256 to 256, of an angle where 256 is a whole turn
int16_t AuroraClock::wave(uint8_t angle) {
	int16_t a = angle & 127;
	int16_t v = (a * (128 - a)) >> 4;
	return angle & 128 ? -v : v;
}

// How high the curtain hangs at x pixels from the left of the first display, 0-255: folds that drift
uint8_t AuroraClock::curtain(int32_t x) const {
	int16_t slow = wave((uint8_t)(x + frame));
	int16_t mid = wave((uint8_t)(x * 3 - frame * 2 + 60));
	int16_t fine = wave((uint8_t)(x * 11 + frame * 3));
	int16_t v = 118 + slow / 4 + mid / 5 + fine / 7;
	return v < 0 ? 0 : v > 255 ? 255 : v;
}

void AuroraClock::begin(uint8_t *buffer, uint32_t seed) {
	this->seed = seed ? seed : 1;
	light = buffer;
	shown = buffer + BUFFER_SIZE / 2;

	for (uint8_t d = 0; d < DISPLAYS; d++) {
		for (uint8_t i = 0; i < PARTICLES; i++) {
			Particle &p = particles[d][i];
			p.x = random(WIDTH) * UNIT;
			p.y = (HEIGHT - 1 - random(HEIGHT / 3)) * UNIT;		// They rise into place from the ground
			p.vx = p.vy = 0;
			p.at = (uint32_t)i * 65536 / PARTICLES;
			p.phase = random(256);
			p.pace = random(256);
		}
	}
	for (Wanderer &w : wanderers) {
		newWanderer(w, true);
	}
	resetColors();
	useColors();
	bufferLost();
}

void AuroraClock::bufferLost() {
	for (size_t i = 0; i < BUFFER_SIZE; i++) {
		light[i] = 0;
	}
	for (uint8_t d = 0; d < DISPLAYS; d++) {
		stale[d] = true;
	}
}

void AuroraClock::setGlyph(uint8_t display, char glyph) {
	if (glyphs[display] == glyph) {
		return;
	}
	if (glyphs[display] == NONE) {
		stale[display] = true;
	}
	glyphs[display] = glyph;
	if (shapes[display] == ':' && (glyph == ':' || glyph == ' ')) {
		return;
	}
	shapes[display] = glyph;
	morph[display] = MORPH_FRAMES;

	// Blown up and apart, then they find their new places
	for (Particle &p : particles[display]) {
		p.vx += (int16_t)random(5 * UNIT) - 5 * UNIT / 2;
		p.vy -= random(4 * UNIT);
	}
}

uint16_t* AuroraClock::resetColors() {
	// Night, the violet tops of the rays, blue-green, the green of the lights and their white heart
	static const uint8_t stops[][4] = {
		{ 0, 0, 0, 0 }, { 26, 10, 4, 40 }, { 62, 62, 20, 128 }, { 96, 20, 92, 132 }, { 134, 10, 176, 100 },
		{ 190, 40, 240, 96 }, { 236, 120, 255, 150 }, { 255, 224, 255, 220 }
	};
	uint8_t s = 0;
	for (uint16_t i = 0; i < COLORS; i++) {
		if (i > stops[s + 1][0]) {
			s++;
		}
		int16_t span = stops[s + 1][0] - stops[s][0], at = i - stops[s][0], rgb[3];
		for (uint8_t c = 0; c < 3; c++) {
			rgb[c] = stops[s][c + 1] + (stops[s + 1][c + 1] - stops[s][c + 1]) * at / span;
		}
		colors[i] = (rgb[0] >> 3) << 11 | (rgb[1] >> 2) << 5 | rgb[2] >> 3;
	}
	return colors;
}

void AuroraClock::useColors() {
	for (uint16_t &c : colors) {
		c = c << 8 | c >> 8;	// As the displays take them
	}
	for (bool &s : stale) {
		s = true;
	}
}

// Light at x, y in 1/32 pixels, shared between the four cells around it
void AuroraClock::add(uint8_t *grid, int16_t x, int16_t y, uint8_t amount) {
	const int16_t size = CELL * UNIT;
	if (x < 0 || y < 0 || x >= (COLUMNS - 1) * size || y >= (ROWS - 1) * size) {
		return;
	}
	int16_t column = x / size, row = y / size;
	int16_t right = x - column * size, below = y - row * size;	// 0-95
	uint8_t *cell = grid + row * COLUMNS + column;

	uint16_t parts[4] = {
		(uint16_t)((size - right) * (size - below) / 36 * amount >> 8), (uint16_t)(right * (size - below) / 36 * amount >> 8),
		(uint16_t)((size - right) * below / 36 * amount >> 8), (uint16_t)(right * below / 36 * amount >> 8)
	};
	uint8_t *cells[4] = { cell, cell + 1, cell + COLUMNS, cell + COLUMNS + 1 };
	for (uint8_t i = 0; i < 4; i++) {
		uint16_t v = *cells[i] + parts[i];
		*cells[i] = v > 255 ? 255 : v;
	}
}

void AuroraClock::moveParticles(uint8_t d) {
	uint8_t *grid = light + (size_t)d * COLUMNS * ROWS;
	const uint8_t (*points)[2] = auroraPoints(shapes[d]);
	bool dark = glyphs[d] == ' ';
	bool settling = morph[d] > 0;
	if (settling) {
		morph[d]--;
	}

	for (Particle &p : particles[d]) {
		p.phase += 3 + (p.pace & 3);

		int32_t tx, ty;
		uint8_t flat = 0;		// How level the stroke is here, 0-255: rays rise from level ones
		if (points == nullptr) {
			// Nothing to show: they glimmer low over the ground
			tx = (int32_t)(p.at >> 9) * UNIT + wave(p.phase) / 8;
			ty = (HEIGHT - 10 - (p.pace >> 3)) * UNIT + wave(p.phase + p.pace) / 2;
		} else {
			// To and fro along a part of the stroke, not past its ends
			int32_t place = p.at + (int32_t)wave((frame >> 1) + p.pace) * 7;
			place = place < 0 ? 0 : place > 65535 ? 65535 : place;
			uint32_t at = (uint32_t)place * AURORA_POINTS;
			uint8_t i = at >> 16, next = i + 1 < AURORA_POINTS ? i + 1 : i;
			int16_t part = (at & 0xffff) >> 11;		// 0-31
			int16_t dx = points[next][0] - points[i][0], dy = points[next][1] - points[i][1];
			int16_t ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
			if (ax + ay > 14) {
				dx = dy = 0;		// From one stroke to another
			} else if (ax + ay > 0) {
				flat = 30 + 225 * ax / (ax + ay);
			}
			// Spread over the width of the stroke, more at the sides than the middle, and never quite still
			tx = points[i][0] * UNIT + dx * part + wave(p.pace * 7) / 3 + wave(p.phase) / 6;
			ty = points[i][1] * UNIT + dy * part + wave(p.pace * 13 + 64) / 3 + wave(p.phase * 2 + p.pace) / 7;
		}

		// A spring to its place, looser while the digit forms
		int32_t fx = tx - p.x, fy = ty - p.y;
		if (settling) {
			p.vx = (p.vx * 11 + fx * 4) / 16;
			p.vy = (p.vy * 11 + fy * 4) / 16;
		} else {
			p.vx = (p.vx * 6 + fx * 5) / 16;
			p.vy = (p.vy * 6 + fy * 5) / 16;
		}
		p.x += p.vx;
		p.y += p.vy;

		if (dark) {
			add(grid, p.x, p.y, 5 + (wave(p.phase) >> 6));
			continue;
		}

		add(grid, p.x, p.y, CORE + (wave(p.phase) >> 6));
		const int16_t near = CELL * UNIT;
		add(grid, p.x - near, p.y, HALO);
		add(grid, p.x + near, p.y, HALO);
		add(grid, p.x, p.y - near, HALO);
		add(grid, p.x, p.y + near, HALO);

		uint8_t height = (uint32_t)curtain((int32_t)d * WIDTH + p.x / UNIT) * flat * 5 >> 13;	// 0-39 cells
		uint16_t amount = RAY * 16;
		int16_t y = p.y;
		for (uint8_t i = 1; i <= height; i++) {
			y -= CELL * UNIT;
			add(grid, p.x, y, (amount - amount * i / (height + 1)) >> 4);
		}
	}
}

// A faint curtain in the sky behind the digits, whose lower edge waves on from display to display
void AuroraClock::drawSky(uint8_t d) {
	uint8_t *grid = light + (size_t)d * COLUMNS * ROWS;
	for (int16_t column = 0; column < COLUMNS; column++) {
		int32_t x = (int32_t)d * WIDTH + column * CELL;
		int16_t edge = 38 + wave((uint8_t)((x >> 1) + (frame >> 2))) / 20 + wave((uint8_t)(x - (frame >> 1))) / 40;	// Row
		int16_t height = 14 + (curtain(x * 2) >> 3);
		uint8_t strength = 3 + (curtain(x + 300) * SKY >> 8);
		for (int16_t i = 0; i < height; i++) {
			int16_t row = edge - i;
			if (row >= 0 && row < ROWS) {
				uint8_t &cell = grid[row * COLUMNS + column];
				uint16_t v = cell + strength * (height - i) / height;
				cell = v > 255 ? 255 : v;
			}
		}
	}
}

void AuroraClock::newWanderer(Wanderer &w, bool anywhere) {
	w.x = (anywhere ? (int32_t)random(DISPLAYS * WIDTH) : -(int32_t)random(200)) * UNIT;
	w.y = (12 + random(HEIGHT - 40)) * UNIT;
	w.phase = random(256);
	w.speed = 30 + random(60);
}

void AuroraClock::step() {
	frame++;

	for (uint8_t d = 0; d < DISPLAYS; d++) {
		if (glyphs[d] == NONE) {
			continue;
		}
		uint8_t *cell = light + (size_t)d * COLUMNS * ROWS;
		for (int16_t i = 0; i < COLUMNS * ROWS; i++) {
			uint8_t v = cell[i];
			if (v > 0) {
				cell[i] = v - (v * 43 >> 8) - 1;	// A sixth
			}
		}
		drawSky(d);
		moveParticles(d);
	}

	for (Wanderer &w : wanderers) {
		w.x += w.speed;
		w.phase += 2;
		int32_t x = w.x / UNIT;
		uint8_t d = x / WIDTH;
		if (x >= DISPLAYS * WIDTH) {
			newWanderer(w, false);
		} else if (x >= 0 && glyphs[d] != NONE) {
			add(light + (size_t)d * COLUMNS * ROWS, w.x - (int32_t)d * WIDTH * UNIT, w.y + wave(w.phase) * 2, 34);
		}
	}
}

void AuroraClock::render(uint8_t d, int16_t bottom, Push push, void *context) {
	if (glyphs[d] == NONE) {
		return;
	}
	const uint8_t *now = light + (size_t)d * COLUMNS * ROWS;
	uint8_t *old = shown + (size_t)d * COLUMNS * ROWS;
	bool all = stale[d];
	stale[d] = false;

	// A pixel's colour comes from the four cells around it, so a cell that changed is drawn with the
	// ones above and to the left. All from what's in shown, or an edge would show where drawing stops.
	uint64_t changed = 0;
	uint16_t pixels[CELL * WIDTH];
	int16_t rows = bottom / CELL;

	for (int16_t row = 0; row <= ROWS; row++) {
		uint64_t here = 0;
		if (row < ROWS) {
			for (int16_t c = 0; c < COLUMNS; c++) {
				int16_t v = now[row * COLUMNS + c];
				uint8_t &s = old[row * COLUMNS + c];
				int16_t change = v - s;
				if (all || change > 7 || change < -7 || (v < 4 && s != v)) {
					s = v;
					here |= 1ULL << c;
				}
			}
		}
		uint64_t draw = changed | here;		// Of the row above this one
		changed = here;
		if (row == 0 || row > rows || draw == 0) {
			continue;
		}
		draw |= draw >> 1;

		const uint8_t *top = old + (row - 1) * COLUMNS;
		const uint8_t *below = row < ROWS ? top + COLUMNS : top;
		for (int16_t c = 0; c < COLUMNS;) {
			if (!(draw >> c & 1)) {
				c++;
				continue;
			}
			int16_t end = c + 1;	// On over a single cell that needn't be drawn: starting again costs as much
			while (end < COLUMNS && (draw >> end & 3)) {
				end++;
			}
			int16_t w = (end - c) * CELL;
			for (int16_t i = c; i < end; i++) {
				int16_t r = i + 1 < COLUMNS ? i + 1 : i;
				int16_t a = top[i], b = top[r], e = below[i], f = below[r];
				uint16_t *out = pixels + (i - c) * CELL;
				for (uint8_t y = 0; y < CELL; y++, out += w) {
					int16_t left = a * (3 - y) + e * y, right = b * (3 - y) + f * y;
					out[0] = colors[left * 3 * 57 >> 9];
					out[1] = colors[(left * 2 + right) * 57 >> 9];
					out[2] = colors[(left + right * 2) * 57 >> 9];
				}
			}
			push(context, c * CELL, (row - 1) * CELL, w, CELL, pixels);
			c = end;
		}
	}
}
