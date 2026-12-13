import { createElement, useLayoutEffect, useMemo, useRef, type ReactNode } from 'react';
import { useTranslation } from 'react-i18next';

const XHTML = 'http://www.w3.org/1999/xhtml';
const tags = new Set([
  'p', 'div', 'section', 'article', 'header', 'footer', 'aside', 'nav', 'blockquote',
  'h1', 'h2', 'h3', 'h4', 'h5', 'h6', 'strong', 'b', 'em', 'i', 'u', 's', 'del',
  'span', 'sub', 'sup', 'code', 'pre', 'small', 'mark', 'ol', 'ul', 'li', 'dl', 'dt',
  'dd', 'table', 'thead', 'tbody', 'tfoot', 'tr', 'td', 'th', 'caption', 'figure',
  'figcaption', 'br', 'hr',
]);

function parse(source: string): XMLDocument | null {
  if (source.length > 262144 || /<!ENTITY|<\?xml-stylesheet/i.test(source)) return null;
  if (/<!DOCTYPE/i.test(source.replace(/<!DOCTYPE\s+html\s*>/gi, ''))) return null;
  const doc = new DOMParser().parseFromString(source, 'application/xml');
  if (doc.documentElement.namespaceURI !== XHTML || doc.documentElement.localName !== 'html') {
    return null;
  }
  if (doc.getElementsByTagName('*').length > 3000) return null;
  return doc;
}

function TextRun({
  value,
  disabled,
  onChange,
}: {
  value: string;
  disabled: boolean;
  onChange: (value: string) => void;
}) {
  const ref = useRef<HTMLSpanElement>(null);
  useLayoutEffect(() => {
    const element = ref.current;
    if (element && element.textContent !== value && document.activeElement !== element) {
      element.textContent = value;
    }
  }, [value]);
  return (
    <span
      ref={ref}
      data-testid="native-epub-visual-run"
      contentEditable={disabled ? false : 'plaintext-only'}
      suppressContentEditableWarning
      onKeyDown={(event) => {
        if (event.key === 'Enter') event.preventDefault();
      }}
      onInput={(event) => {
        onChange(event.currentTarget.textContent ?? '');
      }}
    />
  );
}

export function NativeVisualEditor({
  source,
  disabled,
  onChange,
}: {
  source: string;
  disabled: boolean;
  onChange: (source: string) => void;
}) {
  const { t } = useTranslation();
  const doc = useMemo(() => parse(source), [source]);
  const body = doc?.getElementsByTagNameNS(XHTML, 'body')[0];
  if (!doc || !body) return <p>{t('epub.native.visualUnavailable')}</p>;

  const xml = doc;

  function render(node: Node, key: string, depth: number): ReactNode {
    if (depth > 40) return null;
    if (node.nodeType === Node.TEXT_NODE) {
      const data = node as Text;
      if (!data.data.trim()) return data.data;
      return (
        <TextRun
          key={key}
          value={data.data}
          disabled={disabled}
          onChange={(value) => {
            const copy = xml.cloneNode(true) as XMLDocument;
            let target: Node | undefined = copy.getElementsByTagNameNS(XHTML, 'body')[0];
            for (const index of key.split('.')) {
              target = target?.childNodes[Number(index)];
            }
            if (target?.nodeType !== Node.TEXT_NODE) return;
            (target as Text).data = value;
            onChange(new XMLSerializer().serializeToString(copy));
          }}
        />
      );
    }
    if (node.nodeType !== Node.ELEMENT_NODE) return null;
    const element = node as Element;
    if (element.namespaceURI !== XHTML) return null;
    const name = element.localName;
    if (name === 'img') {
      return (
        <span key={key} className="mfbe-native-epub-image">
          {t('epub.native.imagePlaceholder')}: {element.getAttribute('alt') || '—'}
        </span>
      );
    }
    if (name !== 'a' && !tags.has(name)) return null;
    const tag = name === 'a' ? 'span' : name;
    const props: { key: string; colSpan?: number; rowSpan?: number; className?: string } = { key };
    if (name === 'a') props.className = 'mfbe-native-epub-link';
    if (name === 'td' || name === 'th') {
      props.colSpan = Math.min(50, Math.max(1, Number(element.getAttribute('colspan')) || 1));
      props.rowSpan = Math.min(50, Math.max(1, Number(element.getAttribute('rowspan')) || 1));
    }
    if (name === 'br' || name === 'hr') return createElement(tag, props);
    const children = Array.from(element.childNodes).map((child, i) =>
      render(child, key + '.' + i, depth + 1),
    );
    return createElement(tag, props, ...children);
  }

  return (
    <div className="mfbe-native-epub-visual">
      <p className="mfbe-native-epub-visual-hint">{t('epub.native.visualHint')}</p>
      {Array.from(body.childNodes).map((node, i) => render(node, String(i), 0))}
    </div>
  );
}
