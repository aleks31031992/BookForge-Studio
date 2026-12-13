# Test inventory changes — BookForge Studio

## Native EPUB editor preview (stage 2, December 2026)

Requirement: `docs/bookforge-studio.md` — provide a dedicated File command opening an existing EPUB directly, without FB2 conversion; leave the existing FB2 commands intact.

- G7 (`ui-names.json`): add exactly `file.openNativeEpub`, with the existing command's English, Russian and Ukrainian label, tooltip and description. Other commands are unchanged.
- G9 (`menus-hotkeys.json`): insert `file.openNativeEpub` after `file.open` in the File menu. No hotkey changes.
- `ui/tests/unit/app/App.test.tsx`: assert the new menu entry exists, then move one extra position with ArrowDown before testing the Import submenu; preserve the Import/Export assertions.

The three tests failed on commit db731aa because the new command was not reflected in their expected inventories and keyboard navigation. These changes retain the test coverage and reflect the intentional feature. All other expected behavior is unchanged.
