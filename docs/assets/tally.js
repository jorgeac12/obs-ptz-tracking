// Hero demo: the tally button lights the dock frame, like the real toggle.
document.querySelectorAll('.dock').forEach(function (dock) {
	var btn = dock.querySelector('.tally button');
	if (!btn) return;
	btn.addEventListener('click', function () {
		var on = btn.getAttribute('aria-pressed') !== 'true';
		btn.setAttribute('aria-pressed', on ? 'true' : 'false');
		btn.textContent = on ? btn.dataset.on : btn.dataset.off;
		dock.dataset.tracking = on ? 'on' : 'off';
	});
});
