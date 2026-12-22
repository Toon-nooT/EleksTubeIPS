/*
 * Opens an image set (.tar.gz) in the browser, the way the clock's ImageUnpacker does on the clock:
 * gunzip with DecompressionStream, walk the tar, and hand each BMP to the browser's own decoder.
 * Used by the Files page's thumbnails (thumbnails.js). Nothing here touches the clock's state; it
 * only reads /ips/<set>/<name>.tar.gz, which serveStatic() already exposes.
 *
 * window.FacePack.supported   false in browsers without DecompressionStream (then show no previews)
 * window.FacePack.load(url)   Promise of a Map: image name without .bmp -> { blob, width, height, bitDepth, bytes }
 *                             (with .live set to true if it's a live face)
 * window.FacePack.forget(url) drops a cached set, e.g. after it was uploaded again
 * window.FacePack.readTar(u8) the tar reader on its own
 */
window.FacePack = window.FacePack || (function () {
	var cache = {};	// url -> Promise

	function text(tar, from, len) {
		var s = '';
		for (var i = from; i < from + len && tar[i]; i++) {
			s += String.fromCharCode(tar[i]);
		}
		return s;
	}

	function describeBmp(bytes) {
		var ok = bytes.length > 30 && bytes[0] === 0x42 && bytes[1] === 0x4d;
		var v = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
		return {
			// The clock serves files as text/plain; a typed Blob is what an <img> needs
			blob: new Blob([bytes], { type: 'image/bmp' }),
			width: ok ? v.getInt32(18, true) : 0,
			height: ok ? Math.abs(v.getInt32(22, true)) : 0,
			bitDepth: ok ? v.getUint16(28, true) : 0,
			bytes: bytes.length
		};
	}

	function readTar(tar) {
		var images = new Map();
		for (var pos = 0; pos + 512 <= tar.length;) {
			var name = text(tar, pos, 100);
			if (!name) {
				break;	// The two empty blocks that end the archive
			}
			var size = parseInt(text(tar, pos + 124, 12).trim() || '0', 8);
			var type = String.fromCharCode(tar[pos + 156] || 48);
			var prefix = text(tar, pos + 257, 6) === 'ustar' ? text(tar, pos + 345, 155) : '';
			var full = (prefix ? prefix + '/' : '') + name;
			var data = tar.subarray(pos + 512, pos + 512 + size);
			pos += 512 + Math.ceil(size / 512) * 512;

			if (/(^|\/)live\.txt$/.test(full)) {
				images.live = true;	// The clock draws this face itself: the images are stills
			}
			// Regular files only. The clock keeps just the file name, so do the same with "./" and folders.
			if ((type === '0' || type === '\0') && /\.bmp$/i.test(full)) {
				var base = full.split('/').pop();
				if (base.indexOf('._') !== 0) {	// macOS resource forks
					images.set(base.replace(/\.bmp$/i, ''), describeBmp(data));
				}
			}
		}
		return images;
	}

	function fetchSet(url) {
		return fetch(url, { cache: 'no-cache' }).then(function (res) {
			if (!res.ok) {
				var err = new Error(url + ': HTTP ' + res.status);
				err.status = res.status;
				throw err;
			}
			var gunzipped = res.body.pipeThrough(new DecompressionStream('gzip'));
			return new Response(gunzipped).arrayBuffer();
		}).then(function (buffer) {
			return readTar(new Uint8Array(buffer));
		});
	}

	return {
		supported: typeof DecompressionStream !== 'undefined' && typeof Map !== 'undefined',
		load: function (url) {
			if (!cache[url]) {
				cache[url] = fetchSet(url);
				cache[url].catch(function () {
					delete cache[url];	// So it's tried again next time
				});
			}
			return cache[url];
		},
		forget: function (url) {
			delete cache[url];
		},
		readTar: readTar
	};
})();
