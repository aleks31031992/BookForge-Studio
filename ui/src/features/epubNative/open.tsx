import type { CommandContext } from '@/app/commands';

import { NativeEpubWorkspace } from './NativeEpubWorkspace';

let opening = false;

export async function openNativeEpub(ctx: CommandContext): Promise<void> {
  const rpc = ctx.rpc;
  if (!rpc || opening) return;
  opening = true;
  let token: string | undefined;
  try {
    const { paths } = await rpc.call('dialog.openFile', {
      title: ctx.t('epub.native.title'),
      filters: [{ name: ctx.t('epub.filter'), extensions: ['epub'] }],
    });
    const path = paths[0];
    if (!path) return;
    const book = await rpc.call('epub.native.open', { path }, { timeoutMs: 120_000 });
    token = book.token;
    await ctx.dialogs.openCustom<void>(
      (close) => (
        <NativeEpubWorkspace
          book={book}
          sourcePath={path}
          rpc={rpc}
          dialogs={ctx.dialogs}
          onClose={() => close(undefined)}
        />
      ),
      { kind: 'viewer', canClose: () => false },
    );
  } catch {
    await ctx.dialogs.showMessage({
      caption: ctx.t('epub.native.title'),
      text: ctx.t('epub.native.openFailed'),
      icon: 'error',
    });
  } finally {
    try {
      if (token) await rpc.call('epub.native.close', { token });
    } catch {
      // A disconnected core releases its bounded snapshot when the window closes.
    } finally {
      opening = false;
    }
  }
}
