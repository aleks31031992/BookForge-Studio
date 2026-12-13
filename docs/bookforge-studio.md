# BookForge Studio: native EPUB editing

Development branch `feature/unified-editor`. Based on Maxima Fiction Book Editor 0.0.16
(GPL-3.0-only) and the BookForge EPUB project (GPL-3.0). Keep copyright and contributor
notices, the Maxima shell, FB2 editor, and existing import/export paths.

## Stage 1: native EPUB document model (core contract)

An EPUB editing session is independent of an FB2 document. Opening EPUB for native editing
must not invoke the EPUB-to-FB2 importer. Keep all original file payloads, order, relative
paths, package, styles, images, fonts, and navigation. No HTML is executed by the core.

Implement `mfbe::epub::NativeBook` using the existing hardened EPUB container and ZIP writer. Large resources are stored to keep the output inside the existing reader’s compression-ratio limits.
The first milestone:

- `load(path)` reads a bounded snapshot; reject invalid or ambiguous filenames, traversal,
  duplicate/case-colliding names, protected/signed archives, and invalid package/mimetype.
  Do not silently drop files. Keep font-obfuscated files unchanged.
- `package_path()`, `version()`, `entries()`, `read(name)` expose the snapshot only.
- `replace_text(name, bytes)` replaces an existing XHTML, HTML-as-XHTML or CSS resource;
  requires well-formed XHTML (XHTML namespace and root), and UTF-8 CSS without NUL.
  A rejected edit leaves the previous bytes unchanged; no implicit DOM serialisation.
- `save_as(target)` writes atomically, putting the required mimetype first and stored;
  preserve every untouched entry's uncompressed bytes, not ZIP headers, compression
  or file timestamps. The snapshot is immutable on saving and the original is unchanged
  when saving to a different path.
- Initially cap unpacked content to 256 MiB (memory-backed snapshot, not a disk extraction);
  keep the existing container's protections. Saving a working copy must not bypass these
  limits. Do not claim full EPUBCheck validation from XML well-formedness checks.

Tests: EPUB 2/3 round-trip, edit XHTML and CSS with untouched binaries/OPF/navigation,
invalid XML, missing entries, immutable source, traversal, and duplicate names.
The native model has no RPC/UI entry point in this stage.

## Following stages (not implemented by this first milestone)

1. Expose a versioned, local RPC session contract; open/save EPUB directly, without FB2
   conversion. Keep import/export as independent conversions. Add manifest/spine/metadata
   and stable path handling (including EPUB URL encoding).
2. Add resource tree and tabs, XHTML and CSS source/visual editing, undo, cursor mapping,
   find/replace across files, style inspector and editor, tables, lists, navigation, IDs,
   image properties, rename/delete/split/merge with link updates and EPUBCheck.
   Reuse native FB2 tools where semantics match, adapt BookForge EPUB's DOM operations to
   the CEF front end. Untrusted XHTML preview must have no application token, executable
   scripts, remote resources, local file access or editor privileges.
3. Common image transformation: resize proportionally, JPEG recompression 1-100, PNG
   grayscale and threshold black/white, JPEG/PNG conversion, preview and batch apply.
   Keep FB2 binary ID stable; for EPUB, update manifest, resource name and all references
   transactionally when format changes. Preserve undo and never re-encode on plain open/save.
4. Shared spelling, scripts with the existing restricted execution boundary, application
   settings, new project branding and opt-in GitHub updates. Only publish separate packages
   after baseline tests and both FB2/EPUB acceptance tests pass.
