# PocketBook StoryGraph

A native C/InkView reading tracker for PocketBook, designed for the **PocketBook Era Lite (U710)**. It does not use KOReader, requires no jailbreak, stores no StoryGraph credentials, and makes no network requests.

Use it to import a StoryGraph library CSV, search and sort books, update reading status, progress, and ratings offline, and export updated files for manual import back into StoryGraph. An on-demand **Sync** button can also read PocketBook's own library and approximate reading progress into the app's local records. It does not detect which book is currently open in PocketBook's reader; you select the book within this app.

## Current status

- All 4 host suites pass, including AddressSanitizer and UndefinedBehaviorSanitizer runs.
- PocketBook sync tests use a synthetic SQLite WAL database and verify read-only source data, matching, progress, additions, and checked versus unchecked deletion.
- UI event tests simulate realistic DOWN/UP taps on all six main buttons, touch dragging in both directions, drag-versus-tap suppression, whole-star and decimal rating dropdowns, review-pane taps, multiline review editing, keyboard cancellation, and local save/reload. Tests also cover larger font sizes, labeled/non-overlapping detail groups, the Decimal label, and Themes/tropes wording. Refresh tests prove that library drags cause no full or partial refresh until pointer-up, then exactly one non-flashing partial update.
- The UI compiles against both the public 6.5 and versioned 6.11 B288 InkView headers.
- The test executable links against the 6.11 B288 `libinkview.so`; every InkView symbol used by the app resolves against that library. Its only versioned glibc reference is `GLIBC_2.4`. SQLite is bundled, so no firmware `libsqlite3` is required.
- The generated launcher BMPs match the community reference's 106×128, 8-bit header, palette, and file size exactly. Launcher behavior on 6.11.2124 remains unconfirmed.
- **U710.6.11.2124 launched earlier builds and their corrected input handling was confirmed on-device. The latest larger-text, grouped-layout, low-refresh scrolling, and optional launcher-icon build still requires on-device confirmation.** Treat the generated binary as a test build until the checklist below passes on your Era Lite.

## Download and install (test build)

The current PR branch contains a ready-to-test binary; you do not need to compile it:

- **[Open `pocketbook-storygraph.app` on GitHub](https://github.com/Lyooth016/pocketbook-storygraph/blob/vibe/era-lite-csv-e2a6f2/dist/pocketbook-storygraph.app)** and choose **Download raw file**.
- **[View the SHA-256 checksum](https://github.com/Lyooth016/pocketbook-storygraph/blob/vibe/era-lite-csv-e2a6f2/dist/SHA256SUMS)**. From a source checkout, verify it with `sha256sum -c dist/SHA256SUMS`.

Before installing, back up your device. This is an ARM soft-float test build for the Era Lite U710 family, linked against the 6.11 B288 InkView reference library; on-device behavior still needs confirmation.

**When replacing an earlier test build, close the app completely from PocketBook's task manager first.** Otherwise, launching it again can reactivate the old process instead of the replaced file.

1. Connect the Era Lite over USB and open its `applications` folder. Create that folder if it does not exist.
2. Copy the downloaded file into it with the exact name `pocketbook-storygraph.app`.
3. If your computer requires it, mark the file executable. For example, adjust the mount path and run:

   ```sh
   chmod 755 /run/media/$USER/PocketBook/applications/pocketbook-storygraph.app
   ```

4. Eject the device safely, then open **Applications → pocketbook-storygraph**.
5. Test with [the synthetic CSV fixture](https://github.com/Lyooth016/pocketbook-storygraph/blob/vibe/era-lite-csv-e2a6f2/tests/fixtures/storygraph-export.csv) before importing a personal library or uploading anything back to StoryGraph.

If the app does not launch, delete `applications/pocketbook-storygraph.app`; do not replace or modify firmware files. The full verification checklist is below.

## Optional launcher icon

An original open-book-and-star icon is available in normal and focused variants:

- **[View the icon preview](https://github.com/Lyooth016/pocketbook-storygraph/blob/vibe/era-lite-csv-e2a6f2/dist/icons/preview.png)**
- **[Download the normal BMP](https://github.com/Lyooth016/pocketbook-storygraph/blob/vibe/era-lite-csv-e2a6f2/dist/icons/pocketbook-storygraph.bmp)**
- **[Download the focused BMP](https://github.com/Lyooth016/pocketbook-storygraph/blob/vibe/era-lite-csv-e2a6f2/dist/icons/pocketbook-storygraph_f.bmp)**
- **[Read the installation and `view.json` instructions](https://github.com/Lyooth016/pocketbook-storygraph/blob/vibe/era-lite-csv-e2a6f2/dist/icons/README.md)**

The icon is optional and is not embedded in the app binary. Installation requires copying both 106×128, 8-bit BMP files to `applications/icons/` and carefully merging the supplied entry into the **existing** `system/config/desktop/view.json`. Back up that file first. The method comes from community documentation tested on Era firmware 6.8; **6.11.2124 compatibility must be tested on your device**. The app never edits launcher configuration itself.

## Features

- Import a StoryGraph library CSV export.
- Match existing books by ISBN/UID, then by normalized title and author.
- Preserve newer on-device status, progress, rating, review, and reading dates when re-importing.
- Track status, percentage progress, and 0-5 ratings locally with separate whole-star and decimal dropdowns.
- Read larger text and use labeled Progress, Status, Review, and Rating groups on the detail screen.
- Write and edit multiline plain-text reviews with tappable editing areas and explicit Save and Cancel controls.
- Drag to scroll the library, Sync preview, and review lines without triggering a tap when the drag ends.
- Library dragging defers redraw until release, then uses one non-flashing partial update instead of a full-screen flash for every row. Hardware library navigation also uses partial updates.
- Sync from PocketBook only when **Sync** is tapped, with a review preview and default-unchecked deletion boxes.
- Search titles, authors, and ISBN/UID values, with five sorting orders.
- Add books manually by title and author.
- Export a Goodreads-format CSV for StoryGraph's official bulk-import page.
- Export a separate full backup containing local percentage progress.
- Use touch controls or PocketBook hardware keys.

## PocketBook library sync (local only)

**Sync is entirely on demand.** Opening or resuming the app does not scan the PocketBook library, and there is no background daemon. Tap **Sync** only when you want to read the library; a large library may take a moment on the Era Lite.

The app opens this database with `SQLITE_OPEN_READONLY`, uses a short read transaction and busy timeout, and closes it after the scan:

```text
/mnt/ext1/system/explorer-3/explorer-3.db
```

It never writes to PocketBook's database or book files. SQLite reads the WAL sidecars when present, so recently committed PocketBook changes can be visible. The stock reader may still buffer the very latest position until the book is saved, suspended, or closed.

### What Sync does

- Reads visible PocketBook library books that have a file entry.
- Adds new books to the app's local library.
- Updates linked books' PocketBook metadata and approximate local reading progress. Existing ratings and reviews are not changed by Sync.
- Detects previously PocketBook-linked local records that were absent from the latest scan.
- Shows a preview before changing anything. **Cancel** or hardware **Back** discards the preview; **Apply sync** saves the app's local CSV once, atomically. Up/Down navigates the preview and OK toggles a selected missing row.

Matching is conservative: PocketBook book ID first, then file ID/hash/path, then ISBN or unique normalized title/author. Metadata fallback is used only for local records never linked to PocketBook. Ambiguous matches and stale identities are not guessed; they can produce a separate new entry rather than overwriting the wrong book.

Progress comes from PocketBook's `cpage`/`npage` ratio, so it is approximate and can change with font or layout. A book marked completed by PocketBook becomes 100%/read; an incomplete book is capped at 99% so it is not accidentally marked read. If page data is unavailable, an existing local percentage is retained.

### Missing books and deletion

“Missing” means **the record did not appear in the latest PocketBook scan**. It is not proof that the book was deleted. Hidden, moved, SD-card, cloud-only, unindexed, or temporarily unavailable books can cause false positives.

Only local records previously linked to PocketBook become missing candidates. Manual entries and CSV-only records are never deletion candidates. Every missing row has a checkbox that is **unticked by default**:

- **Unticked:** the local app record, progress, and rating remain unchanged. It can appear in a later sync preview again.
- **Ticked and then Apply sync:** only that record is erased from the app's local library, including its local progress and rating.

Sync never deletes a book from PocketBook and never deletes from or synchronizes to the actual StoryGraph website account. StoryGraph export/import remains the separate manual CSV workflow below.

## StoryGraph workflow

StoryGraph does not currently provide a public API; its [API roadmap item](https://roadmap.thestorygraph.com/features/posts/an-api) remains a long-term item. This version therefore uses files rather than live synchronization.

### 1. Import from StoryGraph

1. Request a library export from StoryGraph's **Manage Account** area and download the CSV from the email StoryGraph sends.
2. Copy that CSV to the Era Lite's internal storage or an SD card.
3. Open **PocketBook StoryGraph → Import**.
4. Choose the folder containing the CSV, then choose the file.

The importer requires the StoryGraph `Title`, `Authors`, and `Read Status` headers. Other CSV formats are rejected rather than guessed.

### 2. Track reading

- Tap a book to open its details.
- Use **-5%** and **+5%** to adjust local progress.
- Use **Status** to cycle through to-read, currently-reading, read, and did-not-finish.
- The detail screen uses larger fonts and labeled dividers. **Progress** contains **-5%** and **+5%**; **Rating** contains **Stars** and **Decimal**. **Status** and **Review** have their own labeled columns.
- Use the **Stars** dropdown to choose 0-5 whole stars and the **Decimal** dropdown to choose 0, .25, .5, or .75. Changing one preserves the other where possible; the combined rating is capped at 5 rather than wrapping.
- The detail label formerly called **Tags** is now **Themes/tropes**. This changes only the display wording; the existing field and its Goodreads `Bookshelves` export mapping are unchanged.
- Tap the review area on the details screen, or use **Review**, to open the line-based editor. Tap a line to edit it, tap empty space or **Add line** to append a paragraph or blank line, and **Delete line** to remove the selected line. **Save** stores the review atomically; **Cancel** or hardware **Back** discards all edits made in that editor session.
- Reviews are limited to 8191 UTF-8 bytes in total and 511 UTF-8 bytes per editable line. A longer imported line is preserved and rejected for editing rather than truncated; delete and replace that line if you need to change it.
- Drag vertically to scroll long lists. Hardware **Up/Down** or **Prev/Next** also navigates the library, Sync preview, and review lines. **Library drags do not refresh while your finger moves**: the list redraws once when you release, using a non-flashing `PartialUpdate` for the list area. This replaces the previous full-screen flash on every row. Partial updates can accumulate ghosting; open a book and return to the library for a full cleaning refresh if needed.
- On a book's details, hardware **Up** opens the whole-star dropdown and **Down** opens the decimal dropdown. **Left/Right** or **Minus/Plus** adjusts progress, **OK** changes status, and **Menu** opens the review editor. In the review editor, **OK** edits a line, **Plus** adds a line, **Minus** deletes a line, and **Menu** saves. **Back** returns or cancels.

InkView's system keyboard edits one line at a time, so the review editor deliberately represents paragraphs as separate lines. Reviews are plain text: bold, italic, spoilers, and other rich-text controls are not supported.

Data is saved atomically to:

```text
/mnt/ext1/system/config/pocketbook-storygraph/library.csv
```

### 3. Search and sort

- **Search** opens a keyboard for a case-insensitive substring search across title, author, and ISBN/UID.
- Clear the search text and confirm to restore the full library.
- **Sort**, or the hardware **Menu** key, offers:
  1. **Latest added** (the default)
  2. **First added**
  3. **Title A-Z**
  4. **Rating best to worst**
  5. **Rating worst to best**
- Blank or invalid dates appear last in both date orders. Ties are broken by title, then author.
- The selection stays on the same book when the view changes. Rating changes are re-sorted when you return to the library.

### 4. Export back to StoryGraph

1. Open **Export** and choose a destination folder.
2. The app writes two files, replacing earlier files with the same names:
   - `storygraph-import.csv`: Goodreads-format data for StoryGraph.
   - `pocketbook-library-backup.csv`: all app fields, including local percentage progress and PocketBook link metadata.
3. Copy `storygraph-import.csv` to a computer.
4. Review StoryGraph's [bulk-import instructions](https://thestorygraph.freshdesk.com/support/solutions/articles/79000146300-bulk-import-template), then upload the file through its [Goodreads import page](https://app.thestorygraph.com/import-goodreads).

**Important:** StoryGraph's bulk importer accepts Goodreads-format CSV, not live progress. Percentage progress remains in the local backup and is not uploaded. `Date Read` is exported only for books marked read. Review the import preview carefully because bulk imports can create duplicates or change reading data.

The upload file keeps StoryGraph's required **22 Goodreads headings exactly unchanged**. `My Rating` receives the local rating and `My Review` receives the plain-text review, including newlines. Fractional values such as `4.25` are exported exactly; the app does not silently round them. StoryGraph's official bulk-import documentation does not confirm whether its importer accepts fractional values, so **check the actual import preview before confirming**. If whole stars are required, set whole-star ratings before exporting.

Moods, pace, character questions, content warnings, additional theme/trope fields beyond the existing Bookshelves mapping, and rich-text formatting are not new upload columns: the official Goodreads bulk-import documentation provides no exact-heading mapping for those StoryGraph-specific controls. The separate full backup remains the file that preserves all local app fields; do not upload that backup as the Goodreads import file.

Test the round trip with `tests/fixtures/storygraph-export.csv` before using a personal library export. CSV exports contain personal reading data; do not commit them.

## Build

### Host tests

```sh
./pb test
```

The tests cover quoted CSV fields, multiline reviews, UTF-8 BOM input, HTML entities, status mapping, exact quarter-step rating setting and bounds, ISBN checksums, ASIN/UID rejection, local-progress and review preservation, the exact 22-column upload header, backup round trips, atomic storage, case-insensitive search, and all five sort orders. The PocketBook suite creates a synthetic WAL database and covers read-only loading, hidden books, stable and ambiguous matching, stale identities, additions, approximate and completed progress, default-unchecked retention, checked local deletion, and preservation of PocketBook links across StoryGraph CSV imports. The UI suite uses a small InkView stub to send realistic DOWN/UP taps, navigate folders and rating menus, drag lists in both directions, suppress taps after drags, tap review panes and empty space, enforce review-line limits without truncation, edit and cancel multiline reviews, and verify foreground activation, panel disabling, repaint handling, persistence, and event return values. It also checks the larger font sizes, labeled detail-group geometry, Decimal and Themes/tropes wording. Refresh assertions reject any full or partial update during a library drag or repaint, require exactly one correctly bounded partial update on release, and verify partial rather than full refreshes for hardware navigation.

### InkView header check

```sh
./pb setup
./pb syntax
```

### ARM application

```sh
./pb setup
./pb build
```

The output is:

```text
build-arm-sdk/pocketbook-storygraph.app
```

To regenerate the downloadable artifact and its checksum as well:

```sh
./pb package
```

That writes `dist/pocketbook-storygraph.app` and `dist/SHA256SUMS`. The checksum file covers the app and all files in `dist/icons/`.

To regenerate the original launcher icon pair and preview using only Python's standard library:

```sh
python3 tools/generate_launcher_icon.py
```

See `dist/icons/README.md` before installing the optional launcher assets.

`./pb setup` makes a shallow clone of the public `pocketbook/SDK_6.3.0` repository, branch `6.5`. To use an existing SDK checkout instead:

```sh
PB_SDK_ROOT=/path/to/SDK-B288 ./pb build
```

To check or link against a specific firmware's InkView files instead, set `PB_INKVIEW_INCLUDE_DIR` to the directory containing `inkview.h` and `PB_INKVIEW_DIR` to the directory containing `libinkview.so`:

```sh
PB_SDK_ROOT=/path/to/SDK-B288 \
PB_INKVIEW_INCLUDE_DIR=/path/to/inkview-6.11/include \
PB_INKVIEW_DIR=/path/to/inkview-6.11/lib \
  ./pb package
```

`PB_INKVIEW_INCLUDE_DIR` also works with `./pb syntax`. Third-party InkView headers are included as system headers so their deprecation notices do not hide warnings in the app's own code.

The build uses the SDK's ARM compiler, ARMv7-A/NEON flags, and soft-float EABI. The SDK and firmware libraries have their own licenses and are not vendored into this repository. The public-domain SQLite 3.53.4 amalgamation is vendored under `vendor/sqlite/` and compiled into the app, avoiding a dependency on the reader's SQLite library. Import and export use an in-app `OpenMenu` folder picker because `OpenDirectorySelector` was removed after InkView 6.5.

### Install over USB

Mount the Era Lite, then run:

```sh
./pb install /run/media/$USER/PocketBook
```

Replace the mount path with the one shown by your operating system. Eject the device safely and open **Applications → pocketbook-storygraph**.

To uninstall, delete `applications/pocketbook-storygraph.app` from the device. Optionally delete `system/config/pocketbook-storygraph/` to remove local reading data.

## Host CLI

The same CSV engine is available without InkView:

```sh
cmake -S . -B build-host -DBUILD_TESTING=ON
cmake --build build-host

CLI=build-host/pocketbook-storygraph-cli
"$CLI" import /tmp/library.csv tests/fixtures/storygraph-export.csv
"$CLI" list /tmp/library.csv
"$CLI" progress /tmp/library.csv 'A & B' 55
"$CLI" status /tmp/library.csv 'A & B'
"$CLI" rate /tmp/library.csv 'A & B'
"$CLI" export /tmp/library.csv /tmp/storygraph-import.csv /tmp/backup.csv
"$CLI" list /tmp/backup.csv
"$CLI" add /tmp/library.csv 'New Book' 'New Author' '9780441478125'
```

## Era Lite verification checklist

1. Back up the device and the app's `library.csv`, and test with the synthetic fixture first.
2. Confirm the app launches from **Applications**, the controls are not clipped, and tapping each of **Sync, Search, Sort, Import, Export, and Add** produces a visible response.
3. Add a manual book, close the app, reopen it, and confirm it persists.
4. Import the fixture and verify all three valid rows appear; the blank-title row is skipped.
5. Change progress and status. Confirm the larger text is readable and the labeled Progress, Status, Review, and Rating groups do not overlap. Open both rating dropdowns, verify whole/decimal combinations and the 5-star limit, then close and reopen to verify persistence. Confirm the detail field reads Themes/tropes.
6. Drag the library and Sync preview in both directions and confirm that releasing a drag does not open a row. In the library, confirm that nothing refreshes while your finger moves and that release causes one non-flashing list-area refresh, not a full-screen flash. Stop if the refresh behavior causes discomfort. Tap the detail review area, the empty review pane, and empty space below existing lines. Add, edit, and cancel a multiline review; then save one and verify it after reopening.
7. Import the same fixture again and confirm newer local values, reviews, and PocketBook link fields are preserved.
8. Search by title, author, and ISBN; clear the search and try every sort order, confirming that each selected row opens the correct book.
9. Open and resume the app without tapping **Sync**; confirm that no scan or sync preview starts.
10. Tap **Sync**, review the detected additions/updates/missing rows, then choose **Cancel**. Confirm that nothing changed.
11. Run **Sync** again and choose **Apply sync** with every missing-book box unticked. Confirm the expected local additions/progress changes and that every missing record remains.
12. Only after another backup, use a disposable test record to verify one ticked deletion. Confirm that only the app's local record is erased; the PocketBook book and library database must remain unchanged.
13. Close and reopen the app to verify sync results persist and that no automatic scan occurs.
14. Export both CSV files and open the full backup with the host CLI's `list` command to verify local progress, reviews, and PocketBook link fields survive.
15. Test touch and hardware Back/Home/Menu/OK behavior. Only then test a copy of a personal StoryGraph export and a StoryGraph import preview, including whether its importer accepts your fractional ratings and multiline plain-text reviews.
16. Only if installing the optional icon, back up `view.json`, follow `dist/icons/README.md`, and verify both normal and focused icons after restarting. Restore the backup if the launcher errors or the icon is incorrect.

If the binary does not launch or the firmware database format is rejected, delete the app binary and use a build linked against the exact staged `U710_6.11.2124` firmware libraries. Do not replace firmware files. Physical Era Lite testing is still required for the actual explorer schema, WAL behavior, progress values, InkView layout, refresh comfort/ghosting, and launcher-icon compatibility.

## License

MIT. See `LICENSE`. Bundled SQLite is in the public domain; see `vendor/sqlite/README.md`.
