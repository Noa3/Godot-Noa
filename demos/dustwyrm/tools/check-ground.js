// Automatic check that the ground really is drawn next to the worm.
// The page is opened with ?dbg=ground, which paints the terrain magenta; the
// script then looks at pixels around the worm, in the lower part of the screen, where mostly terrain is.
//
//   node tools/check-ground.js <url> [chromium path]     (needs playwright-core)
//
// Exit code 0 = ground visible, 1 = not visible. It checks a desktop and a phone-sized window.
const { chromium } = require('playwright-core');
const url = process.argv[2] || 'http://127.0.0.1:18431/index.html';
const exe = process.argv[3] || '/usr/bin/chromium';
const PNG = require('zlib');

function isMagenta(r, g, b) { return b > g + 18 && r > g + 30; }

async function run(name, ctxOpts, tapAt, regions) {
	const browser = await chromium.launch({ executablePath: exe, headless: true, args: ['--no-sandbox', '--enable-gpu', '--ignore-gpu-blocklist', '--use-angle=gl'] });
	const ctx = await browser.newContext(ctxOpts);
	const page = await ctx.newPage();
	const bad = [];
	page.on('pageerror', e => bad.push('PAGEERROR ' + e.message));
	page.on('console', m => { const t = m.text(); if (/shader|glsl|compile|SCRIPT ERROR|Parse Error|USER ERROR|ERROR:/i.test(t) && !/404/.test(t)) bad.push(m.type() + ' ' + t.slice(0, 200)); });
	await page.goto(url + (url.includes('?') ? '&' : '?') + 'dbg=ground');
	// wait until the game really draws (up to 90 s); a page that stays dark fails below
	for (let i = 0; i < 45; i++) {
		await page.waitForTimeout(2000);
		const frac = await page.evaluate(async b64 => {
			const im = new Image(); im.src = 'data:image/png;base64,' + b64; await im.decode();
			const c = document.createElement('canvas'); c.width = im.width; c.height = im.height;
			const g = c.getContext('2d'); g.drawImage(im, 0, 0);
			let n = 0, t = 0;
			for (let y = 0; y < im.height; y += 24) for (let x = 0; x < im.width; x += 24) { const d = g.getImageData(x, y, 1, 1).data; t++; if (d[0] > 90 && d[0] > d[2] + 25) n++; }
			return n / t;
		}, (await page.screenshot()).toString('base64'));
		if (frac > 0.2) break;
	}
	if (ctxOpts.hasTouch) await page.touchscreen.tap(tapAt[0], tapAt[1]); else await page.mouse.click(tapAt[0], tapAt[1]);
	await page.waitForTimeout(4000);
	const shot = await page.screenshot({ path: `ground_${name}.png` });
	// decode through the page itself (no image library needed)
	const res = await page.evaluate(async ({ b64, regions }) => {
		const img = new Image();
		img.src = 'data:image/png;base64,' + b64;
		await img.decode();
		const c = document.createElement('canvas');
		c.width = img.width; c.height = img.height;
		const g = c.getContext('2d');
		g.drawImage(img, 0, 0);
		const sx = img.width / window.innerWidth;
		const out = [];
		for (const [x0, y0, x1, y1] of regions) {
			let hit = 0, n = 0;
			for (let y = y0; y < y1; y += 6) for (let x = x0; x < x1; x += 6) {
				const d = g.getImageData(Math.round(x * sx), Math.round(y * sx), 1, 1).data;
				n++;
				if (d[2] > d[1] + 18 && d[0] > d[1] + 30) hit++;
			}
			out.push(hit / n);
		}
		return out;
	}, { b64: shot.toString('base64'), regions });
	await browser.close();
	if (bad.length) console.log(`${name}: ${bad.length} engine/shader messages:\n  ` + bad.slice(0, 5).join('\n  '));
	const ok = res.every(f => f > 0.3) && bad.length === 0;   // whole lower part of the screen: ground, worm body and dust share it
	console.log(`${name}: magenta share per region ${res.map(f => f.toFixed(2)).join(', ')} -> ${ok ? 'OK' : 'GROUND MISSING'}`);
	return ok;
}

async function twice(f) { return (await f()) || (console.log('retrying once'), await f()); }

(async () => {
	const a = await twice(() => run('desktop', { viewport: { width: 1280, height: 720 }, locale: 'en-US' }, [640, 333],
		[[0, 400, 1280, 720]]));
	const b = await twice(() => run('phone', { viewport: { width: 412, height: 760 }, deviceScaleFactor: 2, isMobile: true, hasTouch: true, locale: 'en-US' }, [206, 380],
		[[0, 330, 412, 760]]));
	process.exit(a && b ? 0 : 1);
})();
