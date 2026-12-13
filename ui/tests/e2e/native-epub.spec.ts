import { existsSync } from 'node:fs';
import path from 'node:path';

import { expect, shownDocId, test } from './fixtures/core';
import { epub } from './fixtures/epubImport';
import { scratchDir } from './fixtures/scratch';

test('native EPUB source editor saves a copy without replacing the FB2 document', async ({
  core,
  page,
}) => {
  test.skip(!core.hasCore, 'needs mfbe-core');
  await core.openApp(page);
  const before = await shownDocId(page);
  const input = epub('epub-3.3.epub');
  const output = path.join(scratchDir('native-epub-'), 'copy.epub');
  await core.enqueueDialog('dialog.openFile', { paths: [input] });
  await page.getByTestId('menu-file').click();
  await page.getByTestId('menu-file-openNativeEpub').click();
  const viewer = page.getByTestId('native-epub');
  await expect(viewer).toBeVisible();
  const entry = viewer
    .getByTestId('native-epub-resource')
    .filter({ hasText: /\.xhtml$/ })
    .and(page.locator('button:enabled'))
    .first();
  await entry.click();
  await viewer.getByTestId('native-epub-code').click();
  const source = viewer.getByTestId('native-epub-source');
  await expect(source).toBeEnabled();
  await source.fill(
    '<html xmlns="http://www.w3.org/1999/xhtml"><head><title>Edited</title></head>' +
      '<body><p>BookForge Studio</p></body></html>',
  );
  await viewer.getByTestId('native-epub-visual').click();
  const run = viewer.getByTestId('native-epub-visual-run').filter({ hasText: 'BookForge Studio' });
  await run.fill('BookForge Studio edited');
  await viewer.getByTestId('native-epub-code').click();
  await expect(source).toHaveValue(/BookForge Studio edited/);
  await core.enqueueDialog('dialog.saveFile', { path: output });
  await viewer.getByTestId('native-epub-save').click();
  await expect.poll(() => existsSync(output)).toBe(true);
  await expect(viewer.getByTestId('native-epub-status')).toContainText(output);
  await viewer.getByTestId('native-epub-close').click();
  await expect(viewer).toBeHidden();
  expect(await shownDocId(page)).toBe(before);
});
