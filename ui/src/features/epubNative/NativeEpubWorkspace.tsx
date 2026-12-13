import { useRef, useState } from 'react';
import { useTranslation } from 'react-i18next';

import { ViewerFrame } from '@/dialogs/Dialog';
import type { Dialogs } from '@/dialogs/types';
import type { RpcClient } from '@/rpc/client';
import type { RpcResult } from '@/rpc/types';

import { NativeVisualEditor } from './NativeVisualEditor';
import './nativeEpub.css';

type Book = RpcResult<'epub.native.open'>;

interface Props {
  book: Book;
  sourcePath: string;
  rpc: RpcClient;
  dialogs: Dialogs;
  onClose: () => void;
}

export function NativeEpubWorkspace({ book, sourcePath, rpc, dialogs, onClose }: Props) {
  const { t } = useTranslation();
  const [name, setName] = useState('');
  const [original, setOriginal] = useState('');
  const [text, setText] = useState('');
  const [dirty, setDirty] = useState(false);
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState('');
  const [savedPath, setSavedPath] = useState('');
  const [query, setQuery] = useState('');
  const [mode, setMode] = useState<'visual' | 'source'>('source');
  const lock = useRef(false);
  const draftDirty = name !== '' && text !== original;
  const modified = dirty || draftDirty;

  async function perform(fn: () => Promise<void>): Promise<void> {
    if (lock.current) return;
    lock.current = true;
    setBusy(true);
    setError('');
    try {
      await fn();
    } finally {
      lock.current = false;
      setBusy(false);
    }
  }

  async function applyDraft(): Promise<boolean> {
    if (!draftDirty) return true;
    try {
      await rpc.call('epub.native.replace', { token: book.token, name, text });
      setOriginal(text);
      setDirty(true);
      return true;
    } catch {
      setError(t('epub.native.editFailed'));
      return false;
    }
  }

  async function selectResource(next: string): Promise<void> {
    if (next === name) return;
    await perform(async () => {
      if (!(await applyDraft())) return;
      try {
        const result = await rpc.call('epub.native.read', { token: book.token, name: next });
        setName(next);
        setMode(/\.x?html?$/i.test(next) ? 'visual' : 'source');
        setText(result.text);
        setOriginal(result.text);
      } catch {
        setError(t('epub.native.readFailed'));
      }
    });
  }

  async function saveCopy(): Promise<void> {
    await perform(async () => {
      if (!(await applyDraft())) return;
      try {
        const result = await rpc.call('dialog.saveFile', {
          title: t('epub.native.saveCopy'),
          filters: [{ name: t('epub.filter'), extensions: ['epub'] }],
          defaultPath: savedPath || sourcePath.replace(/\.epub$/i, '_v2.epub'),
        });
        if (!result.path) return;
        const path = result.path;
        await rpc.call('epub.native.saveAs', { token: book.token, path }, { timeoutMs: 120_000 });
        setSavedPath(path);
        setDirty(false);
      } catch {
        setError(t('epub.native.saveFailed'));
      }
    });
  }

  async function requestClose(): Promise<void> {
    if (lock.current) return;
    if (modified) {
      await perform(async () => {
        const answer = await dialogs.showMessage({
          caption: t('epub.native.title'),
          text: t('epub.native.discard'),
          icon: 'question',
          buttons: 'yesNo',
          defaultButton: 'no',
        });
        if (answer === 'yes') onClose();
      });
      return;
    }
    onClose();
  }

  const canVisual = /\.x?html?$/i.test(name);
  const visible = book.entries.filter((entry) =>
    entry.name.toLocaleLowerCase().includes(query.toLocaleLowerCase()),
  );

  return (
    <ViewerFrame
      label={t('epub.native.title')}
      onClose={() => void requestClose()}
      className="mfbe-native-epub"
      testId="native-epub"
      initialFocus="[data-testid='native-epub-filter']"
    >
      <header className="mfbe-native-epub-header">
        <div className="mfbe-native-epub-title">
          <strong>{t('epub.native.title')}</strong>
          <span title={sourcePath}>{sourcePath}</span>
        </div>
        <button
          type="button"
          title={t('epub.native.saveCopy')}
          data-testid="native-epub-save"
          disabled={busy}
          onClick={() => void saveCopy()}
        >
          {t('epub.native.saveCopy')}
        </button>
        <button
          type="button"
          title={t('epub.native.close')}
          data-testid="native-epub-close"
          disabled={busy}
          onClick={() => void requestClose()}
        >
          {t('epub.native.close')}
        </button>
      </header>
      <div className="mfbe-native-epub-main">
        <aside className="mfbe-native-epub-resources">
          <label htmlFor="native-epub-filter">{t('epub.native.resources')}</label>
          <input
            id="native-epub-filter"
            data-testid="native-epub-filter"
            type="search"
            title={t('epub.native.filter')}
            placeholder={t('epub.native.filter')}
            value={query}
            onChange={(event) => setQuery(event.currentTarget.value)}
          />
          <div className="mfbe-native-epub-list">
            {visible.map((entry) => (
              <button
                type="button"
                title={
                  entry.editable ? entry.name : t('epub.native.readOnly', { name: entry.name })
                }
                key={entry.name}
                className={entry.name === name ? 'selected' : undefined}
                data-testid="native-epub-resource"
                disabled={!entry.editable || busy}
                onClick={() => void selectResource(entry.name)}
              >
                {entry.name}
              </button>
            ))}
          </div>
        </aside>
        <section className="mfbe-native-epub-editor">
          <div className="mfbe-native-epub-mode">
            <span>{name || t('epub.native.chooseResource')}</span>
            {canVisual && (
              <button
                type="button"
                title={t('epub.native.visual')}
                data-testid="native-epub-visual"
                aria-pressed={mode === 'visual'}
                disabled={busy}
                onClick={() => setMode('visual')}
              >
                {t('epub.native.visual')}
              </button>
            )}
            <button
              type="button"
              title={t('epub.native.code')}
              data-testid="native-epub-code"
              aria-pressed={mode === 'source'}
              disabled={busy || !name}
              onClick={() => setMode('source')}
            >
              {t('epub.native.code')}
            </button>
          </div>
          {mode === 'visual' && canVisual ? (
            <NativeVisualEditor key={name} source={text} disabled={busy} onChange={setText} />
          ) : (
            <textarea
              id="native-epub-source"
              data-testid="native-epub-source"
              aria-label={t('epub.native.source')}
              title={t('epub.native.source')}
              disabled={!name || busy}
              spellCheck={false}
              wrap="off"
              value={text}
              onChange={(event) => setText(event.currentTarget.value)}
            />
          )}
        </section>
      </div>
      <footer className="mfbe-native-epub-status" aria-live="polite">
        {error ? (
          <span role="alert">{error}</span>
        ) : (
          <span data-testid="native-epub-status">
            {busy
              ? t('epub.native.working')
              : modified
                ? t('epub.native.modified')
                : savedPath
                  ? t('epub.native.saved', { path: savedPath })
                  : t('epub.native.ready')}
          </span>
        )}
      </footer>
    </ViewerFrame>
  );
}
