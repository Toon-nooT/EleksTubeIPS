/*
 * Browses a collection of clock faces that is on this computer or phone, not on the clock: opened from the
 * Files page as a folder, a .zip or a number of .tar.gz files. Shows previews, searches, filters by category
 * and tag, and uploads what's selected through the same POST /upload_face as the page's Upload button.
 * Nothing is sent before that, and the clock isn't asked for anything.
 *
 * If there's a faces.json (tools/facekit/catalog.mjs in the fork's repository makes it), names, categories,
 * tags and the 8 and 4-bit versions of a face come from there:
 *   { "version": 1, "same": { "<tag>": "other words for it" }, "looks": ["red", ...], "faces": [ { "name", "category", "tags": [],
 *     "author", "files": { "8bit": "<path>", "4bit": "<path>", "live": "<path>" } } ] }
 * Tags in "looks" say what a face looks like, not what it is: they come after the others.
 * Otherwise from the folders and file names. Paths are from where faces.json is.
 *
 * window.FaceBrowser.open()                     shows it
 * window.FaceBrowser.read(files)                Promise of the faces in a FileList or array of Files
 * window.FaceBrowser.matches(face, words, tags) the search
 */
(function (root) {
	var MAX_NAME = 25;				// ImageUnpacker::isValidName()
	var BLOCK = 4096;				// Files take whole blocks on the clock
	var KEEP_FREE = 600 * 1024;		// Room to unpack the face in use
	var VARIANTS = { '8bit': '8-bit', '4bit': '4-bit', live: 'live' };

	// ---- Reading a collection ----

	function baseName(path) {
		return path.split('/').pop();
	}

	// Files as { path, size, blob() }, whether they're loose, in a folder or in a .zip
	function fromFile(file) {
		return { path: file.webkitRelativePath || file.name, size: file.size, blob: function () { return Promise.resolve(file); } };
	}

	function bytes(blob) {
		return blob.arrayBuffer().then(function (buffer) { return new DataView(buffer); });
	}

	// The list at the end of a .zip. The files stay in it until they're needed.
	function fromZip(file) {
		var tail = Math.min(file.size, 65557);
		return bytes(file.slice(file.size - tail)).then(function (v) {
			var end = v.byteLength - 22;
			while (end >= 0 && v.getUint32(end, true) !== 0x06054b50) {
				end--;
			}
			if (end < 0) {
				throw new Error(file.name + ' is not a .zip file');
			}
			var size = v.getUint32(end + 12, true), start = v.getUint32(end + 16, true);
			if (start === 0xffffffff) {
				throw new Error(file.name + ' is too large, unzip it and open the folder');
			}
			return bytes(file.slice(start, start + size));
		}).then(function (v) {
			var list = [], text = new TextDecoder();
			for (var p = 0; p + 46 <= v.byteLength && v.getUint32(p, true) === 0x02014b50;) {
				var nameLength = v.getUint16(p + 28, true);
				list.push(zipEntry(file, text.decode(new Uint8Array(v.buffer, p + 46, nameLength)), v.getUint16(p + 10, true),
					v.getUint32(p + 20, true), v.getUint32(p + 24, true), v.getUint32(p + 42, true)));
				p += 46 + nameLength + v.getUint16(p + 30, true) + v.getUint16(p + 32, true);
			}
			return list;
		});
	}

	function zipEntry(file, path, method, packed, size, at) {
		return {
			path: path, size: size,
			blob: function () {
				return bytes(file.slice(at, at + 30)).then(function (v) {
					var from = at + 30 + v.getUint16(26, true) + v.getUint16(28, true);
					var data = file.slice(from, from + packed);
					if (method === 0) {
						return data;
					}
					if (method !== 8) {
						throw new Error('Unknown compression in ' + file.name);
					}
					return new Response(data.stream().pipeThrough(new DecompressionStream('deflate-raw'))).blob();
				});
			}
		};
	}

	function isArchive(entry) {
		return /\.tar\.gz$/i.test(entry.path) && baseName(entry.path).indexOf('._') !== 0 && !/(^|\/)__MACOSX\//.test(entry.path);
	}

	function source(entry) {
		return { file: baseName(entry.path), size: entry.size, blob: entry.blob };
	}

	// Without a faces.json: what the folders are called, and the words of the name
	function guess(entries) {
		var faces = {}, list = [];
		entries.forEach(function (entry) {
			var parts = entry.path.split('/'), name = parts.pop().replace(/\.tar\.gz$/i, '');
			var folder = parts.length ? parts[parts.length - 1] : '';
			var variant = /_4bpp$/i.test(name) || /^4.?bit$/i.test(folder) ? '4bit' : /_live$/i.test(name) ? 'live' : '8bit';
			var short = name.replace(/_4bpp$/i, '');
			if (/^[48].?bit$/i.test(folder)) {
				folder = parts.length > 1 ? parts[parts.length - 2] : '';
			}
			var face = faces[short.toLowerCase()];
			if (!face || face.files[variant]) {
				face = { name: face ? name : short, category: folder, tags: variant === 'live' ? ['live'] : [], files: {} };
				faces[face.name.toLowerCase()] = face;
				list.push(face);
			}
			face.files[variant] = source(entry);
		});
		return list;
	}

	function withCatalog(catalog, dir, entries) {
		var byPath = {}, list = [];
		entries.forEach(function (entry) { byPath[entry.path] = entry; });
		(catalog.faces || []).forEach(function (f) {
			var files = {}, any = false;
			Object.keys(f.files || {}).forEach(function (variant) {
				var entry = byPath[dir + f.files[variant]];
				if (entry) {
					files[variant] = source(entry);
					delete byPath[entry.path];
					any = true;
				}
			});
			if (any) {
				list.push({ name: String(f.name), category: String(f.category || ''), tags: (f.tags || []).map(String), author: f.author, files: files });
			}
		});
		// And what was added since it was made. Not from elsewhere, such as the rest of a repository.
		return list.concat(guess(Object.keys(byPath).filter(function (p) { return p.indexOf(dir) === 0; }).map(function (p) { return byPath[p]; })));
	}

	function read(files) {
		var same = {}, looks = [];
		return Promise.all(Array.from(files).map(function (file) {
			return /\.zip$/i.test(file.name) ? fromZip(file) : [fromFile(file)];
		})).then(function (lists) {
			var entries = [].concat.apply([], lists), archives = entries.filter(isArchive);
			var catalogs = entries.filter(function (e) { return baseName(e.path) === 'faces.json'; });
			catalogs.sort(function (a, b) { return a.path.split('/').length - b.path.split('/').length; });
			if (!catalogs.length) {
				return guess(archives);
			}
			return catalogs[0].blob().then(function (blob) { return blob.text(); }).then(JSON.parse).then(function (catalog) {
				same = catalog.same || {};
				looks = catalog.looks || [];
				return withCatalog(catalog, catalogs[0].path.slice(0, -'faces.json'.length), archives);
			}).catch(function () {
				return guess(archives);		// Not one of ours
			});
		}).then(function (faces) {
			faces.forEach(function (f) {
				f.text = ' ' + [f.name, f.category, f.author || ''].concat(f.tags, f.tags.map(function (t) { return same[t] || ''; })).join(' ')
					.toLowerCase().replace(/[^\p{L}\p{N}]+/gu, ' ') + ' ';
			});
			faces.looks = looks;
			return faces.sort(function (a, b) { return a.name.localeCompare(b.name, undefined, { numeric: true }); });
		});
	}

	// Each word of the search has to start a word of the face's name, category, author or tags
	function matches(face, words, tags) {
		return tags.every(function (t) { return face.tags.indexOf(t) >= 0; }) &&
			words.toLowerCase().split(/[^\p{L}\p{N}]+/u).every(function (w) { return !w || face.text.indexOf(' ' + w) >= 0; });
	}

	root.FaceBrowser = root.FaceBrowser || { open: function () {}, read: read, matches: matches };
	if (typeof document === 'undefined' || !root.jQuery || root.FaceBrowser.ready) {
		return;		// Just the reading, for the tests, or set up already: pages can be loaded twice
	}
	root.FaceBrowser.ready = true;

	// ---- On the page ----

	var faces = [], looks = [], shown = [], selected = new Set(), chosenTags = [], onClock = {};
	var quality = '8bit', allTags = false, uploading = null, ui = null, lastFocus = null;

	function el(tag, attributes, children) {
		var e = document.createElement(tag);
		Object.keys(attributes || {}).forEach(function (k) {
			if (k === 'text') {
				e.textContent = attributes[k];
			} else if (k.indexOf('on') === 0) {
				e.addEventListener(k.slice(2), attributes[k]);
			} else if (attributes[k] !== false && attributes[k] != null) {
				e.setAttribute(k, attributes[k] === true ? '' : attributes[k]);
			}
		});
		(children || []).forEach(function (c) { if (c) { e.appendChild(c); } });
		return e;
	}

	function size(n) {
		return n >= 1048576 ? (n / 1048576).toFixed(1) + ' MB' : Math.round(n / 1024) + ' KB';
	}

	function plural(n, word) {
		return n + ' ' + word + (n === 1 ? '' : 's');
	}

	// The version to upload: the wanted one, or else what there is
	function versionOf(face) {
		var v = face.files[quality] ? quality : Object.keys(face.files)[0];
		return { kind: v, file: face.files[v] };
	}

	function problemWith(face) {
		var name = versionOf(face).file.file.replace(/\.tar\.gz$/i, '');
		return name.length > MAX_NAME ? 'Its name is longer than ' + MAX_NAME + ' characters' : /[^ -~]|[\\"]/.test(name) ? 'Its name has characters the clock can\'t use' : '';
	}

	function readClock() {
		onClock = {};
		$('#face_files a').each(function () {
			var m = (this.getAttribute('onclick') || '').match(/showDeletePopup\('([^']+)'\)/);
			if (m) {
				onClock[m[1].toLowerCase()] = true;
			}
		});
	}

	function isOnClock(face) {
		return Object.keys(face.files).some(function (v) { return onClock[face.files[v].file.toLowerCase()]; });
	}

	function freeSpace() {
		var n = parseInt($('#fs_free').first().text().replace(/[^\d]/g, ''), 10);
		return isNaN(n) ? null : n;
	}

	// ---- Previews: made when a card is in view, the latest first, three at a time ----

	var waiting = [], busy = 0, observer = null;

	function imagesOf(face) {
		return versionOf(face).file.blob().then(function (blob) {
			return new Response(blob.stream().pipeThrough(new DecompressionStream('gzip'))).arrayBuffer();
		}).then(function (buffer) {
			return root.FacePack.readTar(new Uint8Array(buffer));
		});
	}

	function decode(entry) {
		return new Promise(function (resolve, reject) {
			var img = new Image(), url = URL.createObjectURL(entry.blob);
			img.onload = function () { URL.revokeObjectURL(url); resolve(img); };
			img.onerror = function () { URL.revokeObjectURL(url); reject(new Error('Not a picture')); };
			img.src = url;
		});
	}

	// Side by side on black, as the clock has them
	function strip(images, names, height, gap) {
		return Promise.all(names.filter(function (n) { return images.has(n); }).map(function (n) { return decode(images.get(n)); })).then(function (list) {
			var canvas = document.createElement('canvas'), width = Math.round(height * 135 / 240), x = gap;
			canvas.width = Math.max(1, list.length * (width + gap) + gap);
			canvas.height = height + 2 * gap;
			var c = canvas.getContext('2d');
			c.fillRect(0, 0, canvas.width, canvas.height);
			c.imageSmoothingQuality = 'high';
			list.forEach(function (img) {
				var k = Math.min(width / img.width, height / img.height);	// Small ones are stills of a live face
				c.drawImage(img, x + (width - img.width * k) / 2, gap + (height - img.height * k) / 2, img.width * k, img.height * k);
				x += width + gap;
			});
			return canvas;
		});
	}

	function next() {
		while (busy < 3 && waiting.length) {
			preview(waiting.pop());
		}
	}

	function preview(face) {
		busy++;
		imagesOf(face).then(function (images) {
			return strip(images, ['1', '2', 'colon', '3', '4'], 120, 4);
		}).then(function (canvas) {
			face.card.querySelector('img').src = canvas.toDataURL('image/jpeg', 0.85);
		}).catch(function () {
			face.card.classList.add('fb-broken');
		}).then(function () {
			face.previewed = true;
			observer.unobserve(face.card);
			busy--;
			next();
		});
	}

	function watchCards(entries) {
		entries.forEach(function (e) {
			var face = e.target.face, at = waiting.indexOf(face);
			if (e.isIntersecting && !face.previewed && at < 0) {
				waiting.push(face);
			} else if (!e.isIntersecting && at >= 0) {
				waiting.splice(at, 1);		// Scrolled past
			}
		});
		next();
	}

	// ---- The list ----

	function toggle(face, on) {
		if (uploading || (on && problemWith(face))) {
			return;
		}
		if (on) {
			selected.add(face);
		} else {
			selected.delete(face);
		}
		drawCard(face);
		drawBar();
	}

	function makeCard(face) {
		var box = el('input', { type: 'checkbox', 'data-role': 'none', 'aria-label': 'Select ' + face.name, onchange: function () { toggle(face, box.checked); } });
		var card = el('li', { 'class': 'fb-card' }, [
			el('button', { type: 'button', 'class': 'fb-picture', 'aria-label': 'Preview ' + face.name, onclick: function () { showFace(face); } }, [el('img', { alt: '' })]),
			el('label', {}, [box, el('span', { 'class': 'fb-name', text: face.name.replace(/_/g, ' ') })]),
			el('p', { 'class': 'fb-about' })
		]);
		card.face = face;
		return card;
	}

	function drawCard(face) {
		if (!face.card) {
			face.card = makeCard(face);
		}
		var v = versionOf(face), problem = problemWith(face), box = face.card.querySelector('input');
		box.checked = selected.has(face);
		box.disabled = !!problem;
		face.card.classList.toggle('fb-selected', selected.has(face));
		face.card.classList.toggle('fb-there', isOnClock(face));
		face.card.querySelector('.fb-about').textContent = problem || [isOnClock(face) ? 'On the clock' : face.category, VARIANTS[v.kind], size(v.file.size)].filter(Boolean).join(' · ');
		return face.card;
	}

	function countTags(list) {
		var count = {};
		list.forEach(function (f) { f.tags.forEach(function (t) { count[t] = (count[t] || 0) + 1; }); });
		return count;
	}

	function chip(text, count, on, click) {
		return el('button', { type: 'button', 'class': 'fb-chip' + (on ? ' fb-on' : ''), 'aria-pressed': on ? 'true' : 'false', onclick: click }, [
			el('span', { text: text }), count == null ? null : el('small', { text: String(count) })
		]);
	}

	function toggleTag(tag) {
		var at = chosenTags.indexOf(tag);
		if (at >= 0) {
			chosenTags.splice(at, 1);
		} else {
			chosenTags.push(tag);
		}
		draw();
	}

	function draw() {
		var words = ui.search.value, category = ui.category.value, only = ui.only.value;
		shown = faces.filter(function (f) {
			return (!category || f.category === category) && matches(f, words, chosenTags) &&
				(only === '' || (only === 'selected' ? selected.has(f) : isOnClock(f) === (only === 'there')));
		});

		var count = countTags(shown);
		var rest = Object.keys(count).filter(function (t) { return chosenTags.indexOf(t) < 0; });
		rest.sort(function (a, b) {
			return (looks.indexOf(a) >= 0) - (looks.indexOf(b) >= 0) || count[b] - count[a] || a.localeCompare(b);
		});
		var some = allTags ? rest.sort(function (a, b) { return a.localeCompare(b); }) : rest.slice(0, 18);
		ui.tags.replaceChildren.apply(ui.tags, chosenTags.map(function (t) {
			return chip(t + ' ×', null, true, function () { toggleTag(t); });
		}).concat(some.map(function (t) {
			return chip(t, count[t], false, function () { toggleTag(t); });
		}), rest.length > 18 ? [el('button', { type: 'button', 'class': 'fb-more', 'data-all': allTags, text: allTags ? 'Fewer tags' : 'All ' + rest.length + ' tags', onclick: function () { allTags = !allTags; draw(); } })] : []));

		waiting = [];
		observer.disconnect();
		ui.list.replaceChildren.apply(ui.list, shown.map(drawCard));
		shown.forEach(function (f) { if (!f.previewed) { observer.observe(f.card); } });
		ui.scroll.scrollTop = 0;
		ui.count.textContent = !faces.length ? '' : shown.length === faces.length ? plural(faces.length, 'face') : shown.length + ' of ' + plural(faces.length, 'face');
		ui.none.hidden = !faces.length || shown.length > 0;
		ui.start.hidden = faces.length > 0;
		ui.filters.hidden = !faces.length;
		drawBar();
	}

	function drawBar() {
		var total = 0, blocks = 0, free = freeSpace(), warning = '';
		selected.forEach(function (f) {
			var s = versionOf(f).file.size;
			total += s;
			blocks += Math.ceil(s / BLOCK) * BLOCK + BLOCK;
		});
		if (free !== null && selected.size) {
			warning = blocks + 8192 > free ? 'That\'s more than fits on the clock.' : free - blocks < KEEP_FREE ? 'That leaves little room: the clock needs about 0.5 MB to unpack the face in use.' : '';
		}
		ui.bar.hidden = !faces.length;
		ui.total.textContent = (selected.size ? plural(selected.size, 'face') + ' selected, ' + size(total) : 'Nothing selected') + (free === null ? '' : ' · ' + size(free) + ' free on the clock');
		ui.warning.textContent = warning;
		ui.upload.disabled = !selected.size || !!uploading;
		ui.clear.textContent = uploading ? 'Stop' : 'Clear';
		ui.clear.disabled = !uploading && !selected.size;
	}

	// ---- One face, with all of its images ----

	function closeFace() {
		if (ui.one.open) {
			ui.one.close();
		}
	}

	function showFace(face) {
		var pictures = el('div', { 'class': 'fb-pictures', text: 'Loading...' });
		var pick = el('button', { type: 'button', 'class': 'fb-main', onclick: function () { toggle(face, !selected.has(face)); closeFace(); }, text: selected.has(face) ? 'Don\'t select' : 'Select' });
		pick.disabled = !!problemWith(face) || !!uploading;
		ui.one.replaceChildren(
			el('h3', { text: face.name.replace(/_/g, ' ') }), pictures,
			el('p', { text: [face.category, face.author ? 'by ' + face.author : '', Object.keys(face.files).map(function (v) { return (VARIANTS[v] || v) + ' ' + size(face.files[v].size); }).join(', '), problemWith(face)].filter(Boolean).join(' · ') }),
			el('div', { 'class': 'fb-tags' }, face.tags.map(function (t) {
				return chip(t, null, chosenTags.indexOf(t) >= 0, function () { closeFace(); toggleTag(t); });
			})),
			el('div', { 'class': 'fb-buttons' }, [pick, el('button', { type: 'button', text: 'Close', onclick: closeFace })])
		);
		ui.one.showModal();
		imagesOf(face).then(function (images) {
			return Promise.all([['0', '1', '2', '3', '4', '5'], ['6', '7', '8', '9', 'colon', 'am']].map(function (names) { return strip(images, names, 240, 6); }));
		}).then(function (rows) {
			pictures.replaceChildren.apply(pictures, rows);
		}, function () {
			pictures.textContent = 'This file can\'t be shown';
		});
	}

	// ---- Uploading: one at a time, as the clock writes them to its flash ----

	function send(face, blob, progress) {
		return new Promise(function (resolve, reject) {
			var xhr = new XMLHttpRequest(), form = new FormData();
			form.append('file', blob, versionOf(face).file.file);
			xhr.open('POST', '/upload_face');
			xhr.timeout = 120000;
			xhr.upload.onprogress = function (e) { progress(e.loaded / Math.max(1, e.total)); };
			xhr.onload = function () {
				if (xhr.status === 200) {
					resolve();
				} else {
					var err = new Error(xhr.responseText || 'the clock refused it');
					err.status = xhr.status;
					reject(err);
				}
			};
			xhr.onerror = xhr.onabort = function () { reject(new Error('no connection to the clock')); };
			xhr.ontimeout = function () { reject(new Error('the clock takes too long')); };
			xhr.send(form);
		});
	}

	function upload() {
		var queue = Array.from(selected), done = 0, all = queue.length, failed = [];
		if (($('input[name=file_set]:checked').val() || 'faces') !== 'faces') {
			ui.status.textContent = 'Choose Clock Faces on the Files page first.';
			return;
		}
		uploading = { stop: false };
		ui.progress.hidden = false;
		drawBar();

		function step() {
			var face = queue.shift();
			if (!face || uploading.stop) {
				var left = selected.size;
				uploading = null;
				ui.progress.hidden = true;
				ui.status.textContent = plural(done, 'face') + ' uploaded' + (failed.length ? '. Not uploaded: ' + failed.join('; ') : left ? ', ' + left + ' left' : '') + '.';
				readClock();
				faces.forEach(function (f) { if (f.card) { drawCard(f); } });
				drawBar();
				return;
			}
			ui.status.textContent = 'Uploading ' + face.name.replace(/_/g, ' ') + ' (' + (done + failed.length + 1) + ' of ' + all + ')';
			versionOf(face).file.blob().then(function (blob) {
				return send(face, blob, function (part) { ui.progress.value = (done + failed.length + part) / all; });
			}).then(function () {
				done++;
				onClock[versionOf(face).file.file.toLowerCase()] = true;
				selected.delete(face);
				drawCard(face);
			}, function (err) {
				failed.push(face.name.replace(/_/g, ' ') + ' (' + err.message + ')');
				if (!err.status || err.status === 507) {
					uploading.stop = true;		// The next one won't go either
				}
			}).then(step);
		}
		step();
	}

	// ---- The window around it ----

	function load(files) {
		if (!files || !files.length || uploading) {
			return;
		}
		ui.status.textContent = 'Reading...';
		read(files).then(function (list) {
			if (!list.length) {
				ui.status.textContent = 'There are no clock faces (.tar.gz) in there.';
				return;
			}
			faces = list;
			looks = list.looks;
			selected.clear();
			chosenTags = [];
			ui.search.value = '';
			allTags = false;
			ui.only.value = '';
			var count = {}, kinds = {};
			faces.forEach(function (f) {
				count[f.category] = (count[f.category] || 0) + 1;
				Object.keys(f.files).forEach(function (v) { kinds[v] = true; });
			});
			ui.category.replaceChildren.apply(ui.category, [el('option', { value: '', text: 'All categories' })].concat(Object.keys(count).filter(Boolean).sort().map(function (c) {
				return el('option', { value: c, text: c + ' (' + count[c] + ')' });
			})));
			ui.category.hidden = ui.category.options.length < 3;
			ui.quality.hidden = !(kinds['8bit'] && kinds['4bit']);
			ui.status.textContent = '';
			draw();
		}).catch(function (err) {
			ui.status.textContent = err.message;
		});
	}

	function picker(attributes) {
		var input = el('input', Object.assign({ type: 'file', multiple: true, hidden: true, 'data-role': 'none', onchange: function () { load(input.files); input.value = ''; } }, attributes));
		return input;
	}

	function select(options, change, label) {
		return el('select', { 'data-role': 'none', 'aria-label': label, onchange: change }, options.map(function (o) { return el('option', { value: o[0], text: o[1] }); }));
	}

	function build() {
		var folder = picker({ webkitdirectory: true }), loose = picker({ accept: '.zip,.gz,.json,application/zip,application/gzip' }), typing = null;
		var canFolder = 'webkitdirectory' in folder;
		ui = {
			search: el('input', { type: 'search', placeholder: 'Search: xmas, cat, neon blue...', 'aria-label': 'Search', 'data-role': 'none', oninput: function () { clearTimeout(typing); typing = setTimeout(draw, 150); } }),
			category: select([], draw, 'Category'),
			only: select([['', 'All faces'], ['new', 'Not on the clock'], ['there', 'On the clock'], ['selected', 'Selected']], draw, 'Which faces'),
			quality: select([['8bit', '8-bit: best quality'], ['4bit', '4-bit: half the space']], function () { quality = ui.quality.value; faces.forEach(function (f) { if (f.card) { drawCard(f); } }); drawBar(); }, 'Quality'),
			tags: el('div', { 'class': 'fb-tags', role: 'group', 'aria-label': 'Tags' }),
			count: el('span', { 'class': 'fb-count' }),
			list: el('ul', { 'class': 'fb-list' }),
			none: el('p', { 'class': 'fb-none', text: 'No face matches. Remove a tag or a word.' }),
			start: el('div', { 'class': 'fb-start' }, [
				el('p', { text: 'Open a collection of clock faces on this device: ' + (canFolder ? 'a folder, ' : '') + 'a .zip, or a number of .tar.gz files.' }),
				canFolder ? el('p', { text: 'For a folder the browser asks whether to "upload" all of its files. They only go to this page: the clock gets nothing until you select faces and press Upload.' }) : null
			]),
			status: el('p', { 'class': 'fb-status', role: 'status' }),
			progress: el('progress', { max: 1, value: 0, hidden: true }),
			total: el('span', { 'class': 'fb-total' }),
			warning: el('span', { 'class': 'fb-warning' }),
			upload: el('button', { type: 'button', 'class': 'fb-main', text: 'Upload', onclick: upload }),
			clear: el('button', { type: 'button', text: 'Clear', onclick: function () { if (uploading) { uploading.stop = true; } else { selected.clear(); draw(); } } }),
			one: el('dialog', { 'class': 'fb-one', onclick: function (e) { if (e.target === ui.one) { closeFace(); } } })
		};
		ui.filters = el('div', { 'class': 'fb-filters' }, [el('div', { 'class': 'fb-row' }, [ui.search, ui.category, ui.only, ui.quality, ui.count]), ui.tags]);
		ui.bar = el('div', { 'class': 'fb-bar' }, [el('p', {}, [ui.total, ui.warning]), ui.clear, ui.upload]);
		ui.scroll = el('div', { 'class': 'fb-scroll' }, [ui.start, ui.list, ui.none]);
		ui.window = el('div', { id: 'face_browser', role: 'dialog', 'aria-label': 'Browse a collection' }, [
			el('div', { 'class': 'fb-head' }, [
				el('h2', { text: 'Browse a collection' }),
				canFolder ? el('button', { type: 'button', text: 'Open folder', onclick: function () { folder.click(); } }) : null,
				el('button', { type: 'button', text: 'Open .zip or files', onclick: function () { loose.click(); } }),
				el('button', { type: 'button', 'class': 'fb-close', 'aria-label': 'Close', text: '×', onclick: close }), folder, loose
			]),
			ui.filters, ui.scroll, el('div', { 'class': 'fb-foot' }, [ui.status, ui.progress, ui.bar]), ui.one
		]);
		ui.window.addEventListener('keydown', function (e) {
			e.stopPropagation();
			if (e.key === 'Escape' && !ui.one.open) {
				close();
			}
		});
		observer = new IntersectionObserver(watchCards, { root: ui.scroll, rootMargin: '200px' });
	}

	function close() {
		ui.window.remove();
		document.documentElement.classList.remove('fb-shown');
		if (lastFocus && lastFocus.focus) {
			lastFocus.focus();
		}
	}

	root.FaceBrowser.open = function () {
		if (!ui) {
			build();
		}
		lastFocus = document.activeElement;
		readClock();
		document.body.appendChild(ui.window);
		document.documentElement.classList.add('fb-shown');
		draw();
		ui.window.querySelector('button').focus();
	};
	root.FaceBrowser.load = load;

	// Only for clock faces: the clock puts an upload with the kind that the Files page shows
	function button() {
		$('#face_browser_button').toggle(($('input[name=file_set]:checked').val() || 'faces') === 'faces' && !!root.FacePack && root.FacePack.supported);
	}
	$(document).on('change', "input[name='file_set']", button);
	$(document).on('pagecreate', button);
	$(button);
})(typeof window !== 'undefined' ? window : globalThis);
