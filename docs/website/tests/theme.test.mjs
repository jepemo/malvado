import assert from 'node:assert/strict';
import { test } from 'node:test';
import { serveWebsite } from './website-browser.mjs';

const withPage = serveWebsite('index.html');

const html = (page) => page.locator('html');
const landingPicker = (page) => page.getByRole('group', { name: 'Theme' });
const docsPicker = (page) => page.locator('starlight-theme-select:visible select');
const storedTheme = (page) => page.evaluate(() => localStorage.getItem('starlight-theme'));

test('the system default follows the operating system color scheme', async () => {
  for (const [scheme, expected] of [['dark', 'dark'], ['light', 'light']]) {
    await withPage({ colorScheme: scheme }, async (page, origin) => {
      await page.goto(`${origin}/`);
      assert.equal(await html(page).getAttribute('data-theme'), expected);
    });
  }
});

test('the landing picker stores the choice and the docs page reuses it', async () => {
  await withPage({ colorScheme: 'dark' }, async (page, origin) => {
    await page.goto(`${origin}/`);
    const picker = landingPicker(page);

    await picker.getByRole('button', { name: 'Light', exact: true }).click();
    assert.equal(await html(page).getAttribute('data-theme'), 'light');
    assert.equal(await storedTheme(page), 'light');

    await picker.getByRole('button', { name: 'Dark', exact: true }).click();
    assert.equal(await html(page).getAttribute('data-theme'), 'dark');
    assert.equal(await storedTheme(page), 'dark');

    await picker.getByRole('button', { name: 'System', exact: true }).click();
    assert.equal(await storedTheme(page), '');
    assert.equal(await html(page).getAttribute('data-theme'), 'dark');

    await page.goto(`${origin}/docs/`);
    assert.equal(await html(page).getAttribute('data-theme'), 'dark');
    assert.equal(await docsPicker(page).inputValue(), 'auto');
  });
});

test('the docs picker syncs back to the landing page', async () => {
  await withPage({ colorScheme: 'light' }, async (page, origin) => {
    await page.goto(`${origin}/docs/`);
    await docsPicker(page).selectOption('dark');
    assert.equal(await html(page).getAttribute('data-theme'), 'dark');

    await page.goto(`${origin}/`);
    assert.equal(await html(page).getAttribute('data-theme'), 'dark');
    assert.equal(
      await landingPicker(page).getByRole('button', { name: 'Dark', exact: true }).getAttribute('aria-pressed'),
      'true',
    );
  });
});

test('an operating system change applies only while System is selected', async () => {
  await withPage({ colorScheme: 'dark' }, async (page, origin) => {
    await page.goto(`${origin}/`);
    assert.equal(await html(page).getAttribute('data-theme'), 'dark');

    await page.emulateMedia({ colorScheme: 'light' });
    await page.waitForFunction(() => document.documentElement.dataset.theme === 'light');

    const picker = landingPicker(page);
    await picker.getByRole('button', { name: 'Dark', exact: true }).click();
    assert.equal(await html(page).getAttribute('data-theme'), 'dark');

    await page.emulateMedia({ colorScheme: 'dark' });
    await page.emulateMedia({ colorScheme: 'light' });
    assert.equal(await html(page).getAttribute('data-theme'), 'dark');
  });
});

test('an explicit theme persists across reloads and applies before the stylesheet', async () => {
  await withPage({ colorScheme: 'light' }, async (page, origin) => {
    await page.goto(`${origin}/`);
    await landingPicker(page).getByRole('button', { name: 'Dark', exact: true }).click();
    assert.equal(await storedTheme(page), 'dark');

    await page.reload();
    assert.equal(await html(page).getAttribute('data-theme'), 'dark');

    const order = await page.evaluate(() => {
      const script = [...document.querySelectorAll('head script')].find((node) => !node.src);
      const stylesheet = document.querySelector('head link[rel="stylesheet"]');
      return {
        hasInlineScript: Boolean(script),
        scriptBeforeStylesheet: Boolean(
          script && stylesheet
            && (script.compareDocumentPosition(stylesheet) & Node.DOCUMENT_POSITION_FOLLOWING) !== 0,
        ),
      };
    });
    assert.ok(order.hasInlineScript, 'the theme is resolved by an inline head script');
    assert.ok(order.scriptBeforeStylesheet, 'the inline script runs before the stylesheet loads');
  });
});

test('reduced motion paints one static hero field frame', async () => {
  await withPage({ colorScheme: 'dark', reducedMotion: 'reduce' }, async (page, origin) => {
    await page.goto(`${origin}/`);
    const canvas = page.locator('canvas.process-field');
    await canvas.waitFor();

    const painted = await canvas.evaluate((node) => {
      const data = node.getContext('2d').getImageData(0, 0, node.width, node.height).data;
      for (let i = 3; i < data.length; i += 4) if (data[i] !== 0) return true;
      return false;
    });
    assert.ok(painted, 'the hero canvas has painted content');

    const first = await canvas.evaluate((node) => node.toDataURL());
    await page.waitForTimeout(250);
    const second = await canvas.evaluate((node) => node.toDataURL());
    assert.equal(second, first, 'the hero canvas does not animate under reduced motion');
  });
});

test('the landing uses the shared tokens and drops the old warm palette', async () => {
  await withPage({ colorScheme: 'dark' }, async (page, origin) => {
    await page.goto(`${origin}/`);
    assert.equal(await page.locator('body').evaluate((node) => getComputedStyle(node).backgroundColor), 'rgb(16, 18, 24)');

    const hrefs = await page.locator('link[rel="stylesheet"]').evaluateAll((links) => links.map((link) => link.href));
    const css = (await Promise.all(hrefs.map(async (href) => (await page.request.get(href)).text()))).join('\n');
    assert.ok(!css.includes('#e86234'), 'the old orange is gone');
    assert.ok(!css.includes('#fcf4e5'), 'the old cream is gone');

    assert.equal(await landingPicker(page).count(), 1);
  });
});
