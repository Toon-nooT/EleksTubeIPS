/*
 * Recolouring clock faces on the Files page: each face's row gets a Color button that opens a preview
 * with a hue and a strength slider. "Save & Use" stores the two numbers on the clock (POST /face_color,
 * kept in /ips/face_colors.json) and selects the face; the clock then recolours the digits as it draws
 * them. The face's archive is never changed, so Reset puts it back as it was uploaded.
 *
 * The math is a copy of src/FaceColor.h, in whole numbers and in the same order, so the preview shows
 * the pixels the clock will. Change both or neither.
 *
 * A live face, one the clock draws itself, also has a speed and a readability slider. While it's on, the
 * clock follows the sliders before anything is saved.
 *
 * window.FaceColor.apply(r5, g6, b5, shift, strength)   one RGB565 pixel's parts -> (r5 << 11) | (g6 << 5) | b5
 * window.FaceColor.recolor(rgba, hue, strength)          a canvas's pixels, in place
 * window.FaceColor.colorOf(face)                         [hue, strength] saved for a face, or null
 */
(function (root) {
	var HUES = 1536;	// Six sectors of 256 between red, yellow, green, cyan, blue and magenta

	function div(a, b) {
		return Math.trunc(a / b);	// C's integer division
	}

	function shiftOf(hue) {
		return div((hue % 360) * HUES, 360);
	}

	function changes(hue, strength) {
		return (hue % 360) !== 0 || strength !== 0;
	}

	function hsvToRgb(h, s, v) {
		var f = h & 0xff;
		var p = div(v * (255 - s), 255);
		var q = div(v * (255 - div(s * f, 255)), 255);
		var t = div(v * (255 - div(s * (255 - f), 255)), 255);

		switch (h >> 8) {
			case 0: return [v, t, p];
			case 1: return [q, v, p];
			case 2: return [p, v, t];
			case 3: return [p, q, v];
			case 4: return [t, p, v];
			default: return [v, p, q];
		}
	}

	function apply(r5, g6, b5, shift, strength) {
		var r = (r5 << 3) | (r5 >> 2);
		var g = (g6 << 2) | (g6 >> 4);
		var b = (b5 << 3) | (b5 >> 2);

		var max = Math.max(r, g, b);
		if (max === 0) {
			return 0;
		}
		var delta = max - Math.min(r, g, b);

		if (shift !== 0 && delta !== 0) {
			var h;
			if (max === r) {
				h = div((g - b) * 256, delta);
				if (h < 0) {
					h += HUES;
				}
			} else if (max === g) {
				h = 512 + div((b - r) * 256, delta);
			} else {
				h = 1024 + div((r - g) * 256, delta);
			}
			var rgb = hsvToRgb((h + shift) % HUES, div(delta * 255, max), max);
			r = rgb[0]; g = rgb[1]; b = rgb[2];
		}

		if (strength !== 0) {
			var c = hsvToRgb(shift, 255, max);
			r += div((c[0] - r) * strength, 100);
			g += div((c[1] - g) * strength, 100);
			b += div((c[2] - b) * strength, 100);
		}

		return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
	}

	// RGBA bytes from a canvas. Each pixel is cut to RGB565 first, as the clock has it, and alpha is kept.
	function recolor(rgba, hue, strength) {
		if (!changes(hue, strength)) {
			return;
		}
		var shift = shiftOf(hue);
		var lastIn = 0, lastOut = 0;	// Black stays black
		for (var i = 0; i < rgba.length; i += 4) {
			var r5 = rgba[i] >> 3, g6 = rgba[i + 1] >> 2, b5 = rgba[i + 2] >> 3;
			var key = (r5 << 11) | (g6 << 5) | b5;
			if (key !== lastIn) {
				lastIn = key;
				lastOut = apply(r5, g6, b5, shift, strength);
			}
			r5 = lastOut >> 11; g6 = (lastOut >> 5) & 0x3f; b5 = lastOut & 0x1f;
			rgba[i] = (r5 << 3) | (r5 >> 2);
			rgba[i + 1] = (g6 << 2) | (g6 >> 4);
			rgba[i + 2] = (b5 << 3) | (b5 >> 2);
		}
	}

	var math = { HUES: HUES, shiftOf: shiftOf, changes: changes, hsvToRgb: hsvToRgb, apply: apply, recolor: recolor };
	if (typeof module === 'object' && module.exports) {
		module.exports = math;	// For the tests
		return;
	}
	if (root.FaceColor) {
		return;	// Pages can be loaded twice
	}
	root.FaceColor = math;
	if (!root.jQuery) {
		return;	// Just the math, e.g. for the simulator
	}

	// ---- The Files page ----

	var colors = {};	// face -> [hue, strength], and [.., speed, readability] of a live one, from /ips/face_colors.json
	var loaded = null;

	math.colorOf = function (face) {
		var c = colors[face];
		return c && changes(c[0], c[1]) ? c : null;
	};

	function loadColors() {
		loaded = fetch('/ips/face_colors.json', { cache: 'no-cache' }).then(function (res) {
			return res.ok ? res.json() : {};
		}).catch(function () {
			return {};
		}).then(function (json) {
			colors = (json && typeof json === 'object') ? json : {};
			if (root.FaceThumbnails) {
				root.FaceThumbnails.refresh();	// Thumbnails show the saved colours
			}
			return colors;
		});
		return loaded;
	}
	math.ready = function () {
		return loaded || loadColors();
	};

	function currentFileSet() {
		return $('input[name=file_set]:checked').val() || 'faces';
	}

	function swatch(face) {
		var c = math.colorOf(face);
		if (!c) {
			return '';	// The CSS shows a colour wheel
		}
		var rgb = hsvToRgb(shiftOf(c[0]), div(255 * Math.max(c[1], 35), 100), 255);
		return 'rgb(' + rgb.join(',') + ')';
	}

	function decorate(li) {
		var $li = $(li);
		var $a = $li.find('a').first();
		var face = ($a.attr('onclick') || '').match(/setFace\('([^']+)'\)/);
		var file = ($li.find('a').last().attr('onclick') || '').match(/showDeletePopup\('([^']+)'\)/);
		if (!face || !file) {
			return;
		}
		var $btn = $a.find('.face-color-btn');
		if ($btn.length === 0) {
			$btn = $('<span class="face-color-btn" role="button" tabindex="0" title="Color"></span>');
			$btn.on('click keydown', function (e) {
				if (e.type === 'keydown' && e.key !== 'Enter' && e.key !== ' ') {
					return;
				}
				e.preventDefault();
				e.stopPropagation();	// Not the row's own click, which selects the face
				open(face[1], file[1]);
			});
			$a.append($btn);
		}
		$btn.css('background', swatch(face[1]));
	}

	function decorateAll() {
		if (currentFileSet() !== 'faces') {
			$('#face_files .face-color-btn').remove();
			return;
		}
		$('#face_files > li').each(function () { decorate(this); });
	}

	// ---- The popup ----

	var DIGITS = ['1', '2', '3', '4', '5', '6'];
	var popup = { face: null, url: null, images: null, pending: false, live: false, timer: null, tried: false };

	function moves(c) {
		return c.length > 2 && (c[2] !== 100 || c[3] !== 0);
	}

	function request(c) {
		var data = { name: popup.face, hue: c[0], strength: c[1] };
		if (c.length > 2) {
			data.speed = c[2];
			data.readability = c[3];
		}
		return data;
	}

	// Has the clock show what the sliders say, without saving it. Not for every pixel they move.
	function tryOut() {
		if (!popup.live || popup.timer) {
			return;
		}
		popup.timer = setTimeout(function () {
			popup.timer = null;
			if (popup.live) {
				popup.tried = true;
				$.post('/face_color', $.extend(request(sliders()), { 'try': 1 }));
			}
		}, 250);
	}

	function decode(entry) {
		return new Promise(function (resolve, reject) {
			var img = new Image();
			var url = URL.createObjectURL(entry.blob);
			img.onload = function () {
				URL.revokeObjectURL(url);
				var canvas = document.createElement('canvas');
				canvas.width = img.width;
				canvas.height = img.height;
				var ctx = canvas.getContext('2d');
				ctx.drawImage(img, 0, 0);
				resolve(ctx.getImageData(0, 0, img.width, img.height));
			};
			img.onerror = function () { URL.revokeObjectURL(url); reject(new Error('BMP not decodable')); };
			img.src = url;
		});
	}

	function sliders() {
		var c = [parseInt($('#face_color_hue').val(), 10) || 0, parseInt($('#face_color_strength').val(), 10) || 0];
		if (popup.live) {
			c.push(parseInt($('#face_color_speed').val(), 10) || 100, parseInt($('#face_color_readability').val(), 10) || 0);
		}
		return c;
	}

	// The six digits at their real size on black, recoloured the way the clock will, then blended
	function draw() {
		popup.pending = false;
		var canvas = document.getElementById('face_color_preview');
		if (!canvas || !popup.images) {
			return;
		}
		var c = sliders();
		var gap = 8;
		var height = popup.images.reduce(function (h, img) { return Math.max(h, img.height); }, 1);
		canvas.width = popup.images.reduce(function (w, img) { return w + img.width + gap; }, gap);
		canvas.height = height + 2 * gap;
		var ctx = canvas.getContext('2d');
		ctx.fillStyle = '#000';
		ctx.fillRect(0, 0, canvas.width, canvas.height);
		var x = gap;
		popup.images.forEach(function (img) {
			var out = new ImageData(new Uint8ClampedArray(img.data), img.width, img.height);
			recolor(out.data, c[0], c[1]);
			var d = out.data;
			for (var i = 0; i < d.length; i += 4) {	// Onto black, as the clock does
				if (d[i + 3] !== 255) {
					d[i] = div(d[i] * d[i + 3], 255); d[i + 1] = div(d[i + 1] * d[i + 3], 255); d[i + 2] = div(d[i + 2] * d[i + 3], 255);
					d[i + 3] = 255;
				}
			}
			ctx.putImageData(out, x, gap + ((height - img.height) >> 1));
			x += img.width + gap;
		});
	}

	function redraw() {
		if (!popup.pending) {
			popup.pending = true;
			requestAnimationFrame(draw);
		}
	}

	function setSliders(c) {
		$('#face_color_hue').val(c ? c[0] : 0).slider('refresh');
		$('#face_color_strength').val(c ? c[1] : 0).slider('refresh');
		$('#face_color_speed').val(c && c.length > 2 ? c[2] : 100).slider('refresh');
		$('#face_color_readability').val(c && c.length > 2 ? c[3] : 0).slider('refresh');
	}

	function open(face, file) {
		popup.face = face;
		popup.url = '/ips/faces/' + encodeURIComponent(file);
		popup.images = null;
		popup.live = popup.tried = false;
		$('#face_color_live').hide();
		$('#face_color_name').text(face);
		$('#face_color_error').text('');
		$('#face_color_preview').attr('width', 1).attr('height', 1);
		$('#face_color_loading').show();
		setSliders(colors[face]);
		$('#face_color_popup').popup('open');

		var url = popup.url;
		root.FacePack.load(url).then(function (images) {
			if (popup.url === url && images.live) {
				popup.live = true;
				$('#face_color_live').show();
				$('#face_color_popup').popup('reposition', { positionTo: 'window' });
			}
			var names = DIGITS.filter(function (n) { return images.has(n); });
			return Promise.all(names.map(function (n) { return decode(images.get(n)); }));
		}).then(function (images) {
			if (popup.url === url) {
				popup.images = images;
				$('#face_color_loading').hide();
				draw();
			}
		}, function (err) {
			if (popup.url === url) {
				$('#face_color_loading').hide();
				$('#face_color_error').text('No preview: ' + err.message);
			}
		}).then(function () {
			root.FacePack.forget(url);
		});
	}

	function save(c) {
		var face = popup.face;
		$.mobile.loading('show');
		$.ajax({
			url: '/face_color',
			type: 'POST',
			data: request(c),
			cache: false
		}).done(function () {
			popup.tried = false;
			if (changes(c[0], c[1]) || moves(c)) {
				colors[face] = c;
			} else {
				delete colors[face];
			}
			$('#face_color_popup').popup('close');
			decorateAll();
			if (root.FaceThumbnails) {
				root.FaceThumbnails.refresh();
			}
			if (typeof root.setFace === 'function') {
				root.setFace(face);	// "Use": the same as clicking the face
			}
		}).fail(function (xhr) {
			$('#face_color_error').text(xhr.responseText || 'Saving failed');
		}).always(function () {
			$.mobile.loading('hide');
		});
	}

	function watch() {
		var list = document.getElementById('face_files');
		if (!list || list.dataset.faceColor) {
			return;
		}
		list.dataset.faceColor = '1';
		new MutationObserver(decorateAll).observe(list, { childList: true });
		loadColors();
		decorateAll();
	}

	// Delegated, so they work whenever jQuery Mobile builds the page and its widgets
	$(document).on('change input', '#face_color_hue, #face_color_strength', redraw);
	$(document).on('change input', '#face_color_popup input[type=range], #face_color_popup input[type=number]', tryOut);
	$(document).on('click', '#face_color_save', function () { save(sliders()); });
	$(document).on('click', '#face_color_reset', function () { setSliders(null); redraw(); tryOut(); });
	$(document).on('popupafterclose', '#face_color_popup', function () {
		if (popup.tried) {	// Closed without saving: back to how it was
			$.post('/face_color', { name: popup.face, 'try': 0 });
		}
		clearTimeout(popup.timer);
		popup.timer = null;
		popup.live = popup.tried = false;
		popup.face = popup.url = popup.images = null;
	});
	$(document).on('change', "input[name='file_set']", decorateAll);

	$(document).on('pagecreate', watch);
	$(watch);
})(typeof window !== 'undefined' ? window : this);
