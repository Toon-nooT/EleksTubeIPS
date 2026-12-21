/*
 * A small preview of every set on the Files page: a clock face as "12:34", weather icons and slide
 * shows as their first images. Built in the browser from the set's .tar.gz (facepack.js), so the clock
 * does no extra work and nothing is unpacked. The list itself is built by app.html (#face_files); this
 * only adds to its items, so it works with any app.html.
 *
 * Previews are made when an item scrolls into view, one set at a time, and kept until that set is
 * uploaded again. A request the clock turns away (busy unpacking, see maxAppSends) is retried.
 * Browsers without DecompressionStream show the plain list, as before.
 *
 * A clock face shows in the colour saved for it on the Files page, see facecolor.js.
 */
(function () {
	if (window.FaceThumbnails || !window.FacePack || !window.FacePack.supported) {
		return;	// Already set up (pages can be loaded twice), or the browser can't do it
	}

	var HEIGHT = 120;	// Canvas pixels; shown at half that, so it stays sharp on phones
	var GAP = 6;
	var previews = {};	// set url -> Promise of a data: URL
	var queue = [];
	var busy = false;

	// Which images make the preview, for each kind of set
	function pick(fileSet, images) {
		if (fileSet === 'faces') {
			return ['1', '2', 'colon', '3', '4'].filter(function (n) { return images.has(n); });
		}
		var names = Array.from(images.keys()).sort();
		if (fileSet === 'weather') {
			// Daytime icons read best; fall back to anything
			var day = names.filter(function (n) { return /d$/.test(n); });
			names = (day.length >= 4 ? day : names);
		}
		return names.slice(0, fileSet === 'weather' ? 5 : 6);
	}

	function decode(entry) {
		return new Promise(function (resolve, reject) {
			var img = new Image();
			var url = URL.createObjectURL(entry.blob);
			img.onload = function () { URL.revokeObjectURL(url); resolve(img); };
			img.onerror = function () { URL.revokeObjectURL(url); reject(new Error('BMP not decodable')); };
			img.src = url;
		});
	}

	// Tiles side by side on black, each scaled to the same height, like the displays next to each other
	function compose(images, color) {
		var scaled = images.map(function (img) {
			var h = img.height ? HEIGHT : 0;
			return { img: img, w: img.height ? Math.round(img.width * HEIGHT / img.height) : 0, h: h };
		});
		var width = scaled.reduce(function (sum, s) { return sum + s.w; }, 0) + GAP * (scaled.length + 1);
		var canvas = document.createElement('canvas');
		canvas.width = Math.max(width, 1);
		canvas.height = HEIGHT + 2 * GAP;
		var ctx = canvas.getContext('2d');
		ctx.fillStyle = '#000';
		ctx.fillRect(0, 0, canvas.width, canvas.height);
		var x = GAP;
		scaled.forEach(function (s) {
			ctx.drawImage(s.img, x, GAP, s.w, s.h);
			x += s.w + GAP;
		});
		if (color && window.FaceColor) {
			var pixels = ctx.getImageData(0, 0, canvas.width, canvas.height);
			window.FaceColor.recolor(pixels.data, color[0], color[1]);
			ctx.putImageData(pixels, 0, 0);
		}
		return canvas.toDataURL('image/png');
	}

	function build(url, fileSet, color, attempt) {
		return window.FacePack.load(url).then(function (images) {
			var names = pick(fileSet, images);
			if (names.length === 0) {
				return null;
			}
			return Promise.all(names.map(function (n) { return decode(images.get(n)); })).then(function (decoded) {
				return compose(decoded, color);
			});
		}).catch(function (err) {
			// 503: the clock is busy, e.g. unpacking a face. Wait a little and ask again.
			if (attempt < 3 && (!err.status || err.status === 503)) {
				return new Promise(function (r) { setTimeout(r, 1000 * (attempt + 1)); }).then(function () {
					return build(url, fileSet, color, attempt + 1);
				});
			}
			throw err;
		}).finally(function () {
			window.FacePack.forget(url);	// The bytes aren't needed once the preview exists
		});
	}

	// color is [hue, strength] or null
	function preview(url, fileSet, color) {
		var key = url + (color ? '#' + color.join(',') : '');
		if (!previews[key]) {
			previews[key] = new Promise(function (resolve, reject) {
				queue.push(function () {
					return build(url, fileSet, color, 0).then(resolve, reject);
				});
				next();
			});
			previews[key].catch(function () { delete previews[key]; });
		}
		return previews[key];
	}

	// One set at a time: the clock serves files from one task and has little memory to spare
	function next() {
		if (busy || queue.length === 0) {
			return;
		}
		busy = true;
		queue.shift()().catch(function () {}).then(function () {
			busy = false;
			next();
		});
	}

	function currentFileSet() {
		return $('input[name=file_set]:checked').val() || 'faces';
	}

	function decorate(li, fileSet) {
		var $li = $(li);
		var file = ($li.find('a').last().attr('onclick') || '').match(/showDeletePopup\('([^']+)'\)/);
		var face = ($li.find('a').first().attr('onclick') || '').match(/setFace\('([^']+)'\)/);
		var color = (fileSet === 'faces' && face && window.FaceColor && window.FaceColor.colorOf) ? window.FaceColor.colorOf(face[1]) : null;
		var thumbFor = file && fileSet + '/' + file[1] + (color ? '#' + color.join(',') : '');
		if (!file || $li.data('thumb-for') === thumbFor) {
			return;
		}
		var hadThumb = $li.data('thumb-for') !== undefined;
		$li.data('thumb-for', thumbFor);
		$li.find('.face-thumb').remove();	// The colour changed
		var url = '/ips/' + fileSet + '/' + encodeURIComponent(file[1]);
		var $img = $('<img class="face-thumb" alt="">');
		if (hadThumb) {
			$img.addClass('face-thumb-instant');	// Replaced, so don't fold it away and back
		}
		$li.find('a').first().append($img);

		var observer = new IntersectionObserver(function (entries) {
			if (!entries.some(function (e) { return e.isIntersecting; })) {
				return;
			}
			observer.disconnect();
			$li.addClass('face-thumb-loading');
			preview(url, fileSet, color).then(function (dataUrl) {
				if (dataUrl) {
					$img.attr('src', dataUrl).addClass('face-thumb-ready');
				} else {
					$img.remove();
				}
			}, function () {
				$img.remove();	// No preview for this one; the name is still there
			}).then(function () {
				$li.removeClass('face-thumb-loading');
			});
		}, { rootMargin: '100px' });
		observer.observe(li);
	}

	var colorsReady = false;

	function decorateAll() {
		var fileSet = currentFileSet();
		// Faces show in their saved colours, so wait for those rather than make every preview twice
		if (fileSet === 'faces' && !colorsReady && window.FaceColor && window.FaceColor.ready) {
			window.FaceColor.ready().then(function () {
				colorsReady = true;
				decorateAll();
			});
			return;
		}
		$('#face_files > li').each(function () { decorate(this, fileSet); });
	}

	// app.html rebuilds the list whenever the clock sends it, so follow the list rather than the messages
	function watch() {
		var list = document.getElementById('face_files');
		if (!list || list.dataset.thumbnails) {
			return;
		}
		list.dataset.thumbnails = '1';
		new MutationObserver(decorateAll).observe(list, { childList: true });
		decorateAll();
	}

	// An upload replaces a set under the same name, so its preview has to go
	$(document).ajaxSuccess(function (event, xhr, settings) {
		if (settings.url === '/upload_face') {
			var input = document.getElementById('face_file');
			var name = input && input.files && input.files[0] && input.files[0].name;
			if (name) {
				var url = '/ips/' + currentFileSet() + '/' + encodeURIComponent(name);
				Object.keys(previews).forEach(function (key) {
					if (key === url || key.indexOf(url + '#') === 0) {
						delete previews[key];
					}
				});
				// The clock may have sent the new list before this reply, so redo that item too
				$('#face_files > li').each(function () {
					var $li = $(this);
					var thumbFor = $li.data('thumb-for');
					if (thumbFor === currentFileSet() + '/' + name || String(thumbFor).indexOf(currentFileSet() + '/' + name + '#') === 0) {
						$li.removeData('thumb-for').find('.face-thumb').remove();
					}
				});
				decorateAll();
			}
		}
	});

	$(document).on('pagecreate', watch);
	$(watch);
	window.FaceThumbnails = { preview: preview, refresh: decorateAll };
})();
