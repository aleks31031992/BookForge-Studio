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

## Stage 2a: native source workspace and local RPC

A separate File > Edit EPUB command opens an existing EPUB in a full-window modal workspace.
The open FB2 document, undo history and settings remain untouched. Do not alter the existing
File > Import EPUB or File > Open FB2 behavior until the integrated multi-format store is ready.

RPC (authenticated existing loopback channel, independent of `epub.open` import):
- `epub.native.open({path}) -> {token, version, entries: [{name, size, editable}]}`:
  one bounded native session per application window. A successful new open replaces the
  previous snapshot; a failed open does not. Each call after opening checks the token.
- `epub.native.read({token,name}) -> {text}`: only editable text entries, UTF-8 bytes
  without NUL, maximum 2 MiB per file for the initial source editor. No rendering or execution.
- `epub.native.replace({token,name,text}) -> {}`: validate and update the entry; reject invalid
  XHTML and non-UTF-8 text, leave the previous bytes intact on error.
- `epub.native.saveAs({token,path}) -> {bytes}`: atomic output to a different .epub file;
  refuse the source itself (including existing equivalent filesystem paths).
- `epub.native.close({token}) -> {}`: idempotently discard the matching snapshot.

The UI lists archive paths and identifies editable XHTML/CSS resources. Edits stay in the
workspace and are applied before switching resources or saving; a failed apply prevents the
switch/save. The Save Copy action prompts for a different file, then keeps the workspace open.
Closing with unapplied or unsaved changes requires explicit confirmation. The initial visual text view renders a limited, inert XHTML subset, edits existing text nodes,
and preserves the rest of the XML. It does not load book CSS or images. The source editor
remains available for structural edits and larger documents. XML serialization may normalize
syntax after visual edits; simply opening or switching modes does not change the bytes.
No changes to the current FB2 document and no remote content requests.

Tests: RPC token isolation, invalid edits, source preservation, save/reopen, close;
real UI journey with English labels, a changed XHTML page, save copy and return to FB2.
