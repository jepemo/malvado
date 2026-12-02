import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { test } from 'node:test';
import { serveWebsite } from './website-browser.mjs';
import { stable, prerelease } from '../scripts/release.mjs';
import { version } from '../scripts/site-context.mjs';

const withPage = serveWebsite('index.html');

const html = (page) => page.locator('html');
const themeToggle = (page) => page.locator('[data-theme-toggle]');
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
    await themeToggle(page).click();
    assert.equal(await html(page).getAttribute('data-theme'), 'light');
    assert.equal(await storedTheme(page), 'light');

    await themeToggle(page).click();
    assert.equal(await html(page).getAttribute('data-theme'), 'dark');
    assert.equal(await storedTheme(page), 'dark');

    await page.evaluate(() => localStorage.removeItem('starlight-theme'));
    await page.emulateMedia({ colorScheme: 'light' });
    await page.reload();
    assert.equal(await storedTheme(page), null);
    assert.equal(await html(page).getAttribute('data-theme'), 'light');

    await page.goto(`${origin}/docs/`);
    assert.equal(await html(page).getAttribute('data-theme'), 'light');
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
    assert.equal(await themeToggle(page).getAttribute('aria-label'), 'Switch to light theme');
  });
});

test('an operating system change applies only while System is selected', async () => {
  await withPage({ colorScheme: 'dark' }, async (page, origin) => {
    await page.goto(`${origin}/`);
    assert.equal(await html(page).getAttribute('data-theme'), 'dark');

    await page.emulateMedia({ colorScheme: 'light' });
    await page.waitForFunction(() => document.documentElement.dataset.theme === 'light');

    await themeToggle(page).click();
    assert.equal(await html(page).getAttribute('data-theme'), 'dark');

    await page.emulateMedia({ colorScheme: 'dark' });
    await page.emulateMedia({ colorScheme: 'light' });
    assert.equal(await html(page).getAttribute('data-theme'), 'dark');
  });
});

test('an explicit theme persists across reloads and applies before the stylesheet', async () => {
  await withPage({ colorScheme: 'light' }, async (page, origin) => {
    await page.goto(`${origin}/`);
    await themeToggle(page).click();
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

    assert.equal(await themeToggle(page).count(), 1);
  });
});

test('landing widths fit in both themes and show code controls', async () => {
  for (const width of [320, 360, 390, 414, 480, 759, 760, 761, 762, 768, 1024, 1440]) {
    for (const colorScheme of ['light', 'dark']) {
      await withPage({ viewport: { width, height: 900 }, colorScheme }, async (page, origin) => {
        await page.goto(`${origin}/`);
        const layout = await page.evaluate(() => ({
          viewport: innerWidth, document: document.documentElement.scrollWidth,
          overflow: [...document.querySelectorAll('body *')].map((node) => node.getBoundingClientRect())
            .filter((r) => r.width > 0 && (r.left < -1 || r.right > innerWidth + 1)).length,
          tabs: [...document.querySelectorAll('[data-code-showcase] [role=tab]')].every((n) => n.getBoundingClientRect().width > 0),
          copy: document.querySelector('[data-code-showcase] [data-copy]')?.getBoundingClientRect().width > 0,
          install: document.querySelector('.terminal')?.getBoundingClientRect().width > 0,
          preOverflow: [...document.querySelectorAll('[data-code-showcase] pre, .terminal pre')].some((n) => n.scrollWidth > n.clientWidth + 1),
          active: document.querySelectorAll('[data-code-showcase] [data-active]').length,
        }));
        assert.ok(layout.document <= width + 1, `${width}px document width in ${colorScheme}`);
        assert.equal(layout.overflow, 0, `${width}px element bounds in ${colorScheme}`);
        assert.ok(layout.tabs && layout.copy && layout.install, `${width}px controls visible`);
        assert.equal(layout.preOverflow, false);
        assert.equal(layout.active, 1);
        assert.equal(await page.locator('.mobile-nav').evaluate((n) => getComputedStyle(n).display !== 'none'), width <= 760);
      });
    }
  }
});

test('mobile navigation disclosure supports keyboard and links', async () => {
  await withPage({ viewport: { width: 390, height: 844 } }, async (page, origin) => {
    await page.goto(`${origin}/`);
    const nav = page.locator('.mobile-nav');
    const summary = nav.locator('summary');
    await summary.focus();
    await page.keyboard.press('Enter');
    assert.equal(await nav.evaluate((n) => n.open), true);
    assert.ok(await nav.locator('nav a').first().isVisible());
    await page.keyboard.press('Escape');
    assert.equal(await nav.evaluate((n) => n.open), false);
    assert.equal(await summary.evaluate((n) => n === document.activeElement), true);
  });
});

test('code tabs hide inactive panels and copy active source', async () => {
  await withPage({ viewport: { width: 390, height: 844 } }, async (page, origin) => {
    await page.context().grantPermissions(['clipboard-read', 'clipboard-write']);
    await page.goto(`${origin}/`);
    const showcase = page.locator('[data-code-showcase]');
    const tabs = await showcase.getByRole('tab').all();
    for (const [index, folder] of ['helloworld', 'meteors', 'move'].entries()) {
      const tab = tabs[index];
      await tab.focus();
      await page.keyboard.press('Enter');
      const active = showcase.locator('[role=tabpanel][data-active]');
      assert.equal(await active.count(), 1);
      assert.equal(await showcase.locator('[role=tabpanel]:not([data-active])').evaluateAll((nodes) => nodes.every((n) => n.inert && n.getAttribute('aria-hidden') === 'true')), true);
      const source = await readFile(new URL(`../../../examples/${folder}/main.lua`, import.meta.url), 'utf8');
      const expected = source.replace(/^(?:--[^\n]*\n)+\s*/, '').trim();
      await showcase.locator('[data-copy]').click();
      await page.waitForFunction(() => document.querySelector('[data-code-showcase] [data-copy-status]')?.textContent?.trim() === 'Copied!');
      assert.equal(await page.evaluate(() => navigator.clipboard.readText()), expected);
    }
    await page.evaluate(() => {
      navigator.clipboard.writeText = () => Promise.reject(new Error('Clipboard denied'));
    });
    await showcase.getByRole('button', { name: 'Copy code' }).click();
    await page.waitForFunction(() => document.querySelector('[data-code-showcase] [role=status]').textContent.startsWith('Copy failed'));
  });
});

test('the landing and installation guide use the command for their release context', async () => {
  await withPage({}, async (page, origin) => {
    const sdk = version || stable || prerelease;
    const command = 'curl -fsSL https://malvado.dev/install.sh | bash';
    const expected = version || !stable ? `${command} -s -- --version ${sdk}` : command;
    await page.context().grantPermissions(['clipboard-read', 'clipboard-write']);
    await page.goto(`${origin}/`);
    assert.equal(await page.locator('[data-install-command] pre').textContent(), expected);
    await page.getByRole('button', { name: 'Copy install command' }).click();
    assert.equal(await page.evaluate(() => navigator.clipboard.readText()), expected);

    await page.goto(`${origin}/docs/start/installation/`);
    const commands = await page.locator('main pre').allTextContents();
    assert.ok(commands.some((text) => text.trim() === expected));
  });
});

test('switching code tabs preserves hero geometry and only stacks active code on phones', async () => {
  for (const width of [320, 390, 414, 759, 760, 761, 768, 1024, 1440]) {
    for (const colorScheme of ['light', 'dark']) {
      await withPage({ viewport: { width, height: 900 }, colorScheme }, async (page, origin) => {
        await page.goto(`${origin}/`);
        await page.evaluate(() => document.fonts.ready);
        const stacked = width <= 760;
        const stableElements = ['.hero-copy', '.lead', '.actions', '.code-bar',
          ...(stacked ? [] : ['.hero', '.code-window', '.install'])];
        const measure = () => page.evaluate((selectors) => selectors.flatMap((selector) => {
          const { left, top, width, height } = document.querySelector(selector).getBoundingClientRect();
          return [left + scrollX, top + scrollY, width, height];
        }), stableElements);
        const reference = await measure();
        const tabs = page.getByRole('tablist').getByRole('tab');
        const panel = page.getByRole('tabpanel');
        const helloHeight = await panel.evaluate((node) => {
          const pre = node.querySelector('pre');
          if (Math.abs(node.clientHeight - pre.getBoundingClientRect().height) > 1 || node.scrollHeight > node.clientHeight) return 0;
          return node.clientHeight;
        });
        assert.ok(helloHeight, `${width}px Hello World fits with no extra space`);
        const panelHeights = [];
        for (const [action, index] of [['click', 1], ['ArrowRight', 2], ['Home', 0], ['End', 2], ['ArrowRight', 0]]) {
          if (action === 'click') await tabs.nth(index).click();
          else await page.locator('[role=tab][aria-selected=true]').press(action);
          assert.equal(await tabs.nth(index).getAttribute('aria-selected'), 'true');
          assert.equal(await page.getByRole('tabpanel').count(), 1);
          const actual = await measure();
          actual.forEach((value, i) => assert.ok(Math.abs(value - reference[i]) <= 1,
            `${width}px ${colorScheme} after ${action}: ${stableElements[Math.floor(i / 4)]} moved or resized`));
          panelHeights.push(await page.getByRole('tabpanel').evaluate((panel, stacked) => {
            const pre = panel.querySelector('pre');
            if (panel.scrollWidth > panel.clientWidth + 1 || pre.scrollWidth > pre.clientWidth + 1) return -1;
            if (stacked && (panel.scrollHeight > panel.clientHeight + 1 || pre.scrollHeight > pre.clientHeight + 1)) return -1;
            return panel.clientHeight;
          }, stacked));
          assert.ok(panelHeights.at(-1) > 0, `${width}px active code fits`);
          if (!stacked) assert.ok(Math.abs(panelHeights.at(-1) - helloHeight) <= 1);
        }
        if (stacked) assert.ok(panelHeights[1] > panelHeights[2], 'short tab does not reserve space on phones');
        else {
          await tabs.nth(1).click();
          assert.equal(await panel.evaluate((node) => node.scrollTop), 0);
          assert.ok(await panel.evaluate((node) => node.scrollHeight > node.clientHeight), `${width}px long code can scroll vertically`);
          await panel.press('End');
          await page.waitForFunction(() => document.querySelector('[data-active][role=tabpanel]').scrollTop > 0);
          await tabs.nth(0).click();
          await tabs.nth(1).click();
          assert.ok(await panel.evaluate((node) => node.scrollTop > 0), 'returning to a tab restores its scroll position');
        }
      });
    }
  }
});
