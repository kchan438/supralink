// Run with Playwright available to Node. The native build consumes the saved PNG.
const path = require('node:path');
const { pathToFileURL } = require('node:url');
const { chromium } = require('playwright');

async function exportBackplate() {
    const browser = await chromium.launch({ executablePath: process.env.LOCAL_CHROME });
    try {
        const page = await browser.newPage({ viewport: { width: 1172, height: 400 } });
        const preview = path.resolve(__dirname, '../../../docs/superpowers/plans/previews/g-meter.html');
        await page.goto(pathToFileURL(preview).href);
        await page.evaluate(async () => {
            await document.fonts.ready;
            const dashboard = document.getElementById('dashboard');
            dashboard.setAttribute('viewBox', '0 0 1280 430');
            dashboard.setAttribute('preserveAspectRatio', 'none');
            dashboard.style.height = '400px';
            dashboard.querySelectorAll('.value,.big,.held,#holdTicks,#peaks,#trail,#liveDot,' +
                '#pressureFill,#pressureTick,image[y="429"]').forEach(node => node.remove());
            document.getElementById('turnLabel').textContent = 'Last completed turn';
        });
        await page.locator('#dashboard').screenshot({path: path.resolve(__dirname, '../artwork/page-4.png')});
    } finally {
        await browser.close();
    }
}
exportBackplate().catch(error => { console.error(error); process.exitCode = 1; });
