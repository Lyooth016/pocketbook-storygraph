# PocketBook StoryGraph

A native C/InkView reading tracker for PocketBook, designed for the **PocketBook Era Lite (U710)**. It does not use KOReader, requires no jailbreak, stores no StoryGraph credentials, and makes no network requests.

Use it to import a StoryGraph library CSV, search and sort books, update reading status, progress, and ratings offline, and export updated files for manual import back into StoryGraph. An on-demand **Sync** button can also read PocketBook's own library and approximate reading progress into the app's local records. It does not detect which book is currently open in PocketBook's reader; you select the book within this app.

## Current status

- All 4 host suites pass, including AddressSanitizer and UndefinedBehaviorSanitizer runs.
- PocketBook sync tests use a synthetic SQLite WAL database and verify read-only source data, matching, progress, additions, and checked versus unchecked deletion.
- UI event tests simulate realistic DOWN/UP taps on all six main buttons and both scroll buttons, touch dragging in both directions, drag-versus-tap suppression, whole-star and decimal rating dropdowns, and the large review box. Review tests cover sequential paragraph editing, automatic keyboard advancement, keyboard cancellation, Clear/Save/Cancel behavior, long-paragraph rejection without truncation, local save/reload, and the absence of the old line list and counter. Tests also cover larger fonts, labeled/non-overlapping detail groups, the Decimal label, and the hidden Tags display. Refresh tests prove that library and review drags cause no full or partial refresh until pointer-up, then exactly one correctly bounded non-flashing partial update.
- The UI compiles against both the public 6.5 and versioned 6.11 B288 InkView headers.
- The test executable links against the 6.11 B288 `libinkview.so`; every InkView symbol used by the app resolves against that library. Its only versioned glibc reference is `GLIBC_2.4`. SQLite is bundled, so no firmware `libsqlite3` is required.
- The generated launcher BMPs match the community reference's 106×128, 8-bit header, palette, and file size exactly. Launcher behavior on 6.11.2124 remains unconfirmed.
- **U710.6.11.2124 launched earlier builds and their corrected input handling was confirmed on-device. The latest main-screen scroll buttons, hidden Tags display, large review box, low-refresh scrolling, and optional launcher-icon build still require on-device confirmation.** Treat the generated binary as a test build until the checklist below passes on your Era Lite.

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
- Write and edit multiline plain-text reviews in one large scrollable text box with **Edit review**, **Clear**, **Save**, and **Cancel**. There is no visible line list, line numbers, or line counter.
- Use the main screen's **Scroll up** and **Scroll down** buttons, or drag the library, Sync preview, and review text without triggering a tap when the drag ends.
- Library and review dragging defer redraw until release, then use one bounded, non-flashing partial update instead of a full-screen flash for every movement. Hardware library navigation and review scrolling also use partial updates.
- Hide the Tags/Themes-tropes display without deleting its stored data or its Goodreads `Bookshelves` export mapping.
- Sync from PocketBook only when **Sync** is tapped, with a review preview and default-unchecked deletion boxes.
- Search titles, authors, and ISBN/UID values, with five sorting orders.
- Add books manually by title and author.
- Export a CSV matching StoryGraph's official 24-column Goodreads template, with CRLF record endings, for its bulk-import page.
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
- Tags/Themes-tropes are hidden from the detail screen to reduce clutter. **Hiding the display does not delete the field**: it remains in the local backup and in the upload CSV's `Bookshelves` column.
- Tap the review area on the details screen, or use **Review**, to open one large review text box. Drag inside the box or use hardware **Up/Down** or **Prev/Next** to scroll long reviews. The old visible line list, line numbers, and line counter are gone.
- **Edit review** starts at the first paragraph. InkView's system keyboard is single-line, so **OK** replaces the current paragraph and automatically opens the next one; at the end, it opens an empty prompt for a new paragraph. **Cancel on the keyboard** stops the sequence and returns to the large box while preserving the edits made so far. To append, advance through the existing paragraphs with OK and enter text at the empty prompt. OK on an empty prompt adds a blank paragraph and opens another prompt; keyboard Cancel finishes.
- **Save** atomically stores the review. **Cancel** or hardware **Back** discards all changes made in that editor session. **Clear** empties the large box immediately but does not change the saved book until **Save**; choosing **Cancel** after Clear restores the original by discarding the editor session.
- Reviews are limited to 8191 UTF-8 bytes in total and 511 UTF-8 bytes per editable paragraph. A longer imported paragraph remains preserved and visible but is rejected for editing rather than truncated. Use **Clear** and re-enter the review if you need to replace it.
- Drag vertically to scroll long lists and the review box. **Library and review drags do not refresh while your finger moves**: they redraw once when you release, using a non-flashing `PartialUpdate` bounded to the list or review box. This replaces the previous full-screen flash on every movement. Partial updates can accumulate ghosting; open a book and return to the library for a full cleaning refresh if needed.
- On a book's details, hardware **Up** opens the whole-star dropdown and **Down** opens the decimal dropdown. **Left/Right** or **Minus/Plus** adjusts progress, **OK** changes status, and **Menu** opens the review editor. In the review editor, **OK** or **Plus** starts sequential paragraph editing, **Up/Down** scrolls the text, **Menu** saves, and **Back** cancels.

Reviews are plain text: bold, italic, spoilers, and other rich-text controls are not supported. Paragraph breaks are preserved as newlines in local storage and CSV export even though the system keyboard edits one paragraph at a time.

Data is saved atomically to:

```text
/mnt/ext1/system/config/pocketbook-storygraph/library.csv
```

### 3. Search, scroll, and sort

- **Scroll up** and **Scroll down**, above the six main buttons, move the library selection by one row with a bounded partial refresh. Hardware **Up/Down** and **Prev/Next** do the same.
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

The upload file matches StoryGraph's published **24-column Goodreads template exactly**, including `Book Id` and `Author l-f`, and uses CRLF record endings like the official sample. `Book Id` and `Author l-f` are left blank because the app has no reliable values for them; the official sample also leaves `Book Id` blank. A blank author is exported as `Unknown` so the required `Author` cell is not empty. `My Rating` receives the local rating and `My Review` receives the plain-text review, including newlines. Fractional values such as `4.25` are exported exactly; the app does not silently round them. StoryGraph's official sample contains a `4.5` rating, but **check the actual import preview for your values, especially quarter stars, before confirming**.

The visible Tags/Themes-tropes row was removed only from the app's detail screen. Its value is still stored and exported as `Bookshelves`. **Do not delete or reorder any CSV heading:** StoryGraph's official bulk importer requires the exact 24-heading template, even when you do not use or care about compatibility with the Goodreads website. Removing `Bookshelves`, `Book Id`, `Author l-f`, or any other column would break that import format; hiding the app's label does not.

Moods, pace, character questions, content warnings, additional theme/trope fields beyond the existing Bookshelves mapping, and rich-text formatting are not new upload columns: the official Goodreads bulk-import documentation provides no exact-heading mapping for those StoryGraph-specific controls. The separate full backup remains the file that preserves all local app fields; do not upload that backup as the Goodreads import file.

Test the round trip with `tests/fixtures/storygraph-export.csv` before using a personal library export. CSV exports contain personal reading data; do not commit them.

## Build

### Host tests

```sh
./pb test
```

The tests cover quoted CSV fields, multiline reviews, UTF-8 BOM input, HTML entities, status mapping, exact quarter-step rating setting and bounds, ISBN checksums, ASIN/UID rejection, local-progress and review preservation, the exact 24-column upload header and row widths, CRLF record endings outside quoted multiline fields, `Bookshelves` preservation, `Unknown` for blank authors, backup round trips, atomic storage, case-insensitive search, and all five sort orders. The PocketBook suite creates a synthetic WAL database and covers read-only loading, hidden books, stable and ambiguous matching, stale identities, additions, approximate and completed progress, default-unchecked retention, checked local deletion, and preservation of PocketBook links across StoryGraph CSV imports.

The UI suite uses a small InkView stub to send realistic DOWN/UP taps, navigate folders and rating menus, use both main-screen scroll buttons, drag lists and the review box in both directions, and suppress taps after drags. Review tests cover sequential paragraph editing and automatic advancement, keyboard cancellation with internal edits preserved, Save versus Cancel, Clear then Save versus Clear then Cancel, long-paragraph rejection without truncation, persistence, and the absence of visible line-editor labels or counters. The stub also measures clipped text height and checks foreground activation, panel disabling, repaint handling, and event return values. Layout assertions cover larger fonts, labeled detail groups, hidden Tags text, and non-overlapping review controls. Refresh assertions reject any full or partial update during a library or review drag/repaint, require exactly one correctly bounded partial update on release, and verify partial rather than full refreshes for hardware navigation and review scrolling.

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
2. Confirm the app launches from **Applications**, the controls are not clipped, and tapping each of **Scroll up, Scroll down, Sync, Search, Sort, Import, Export, and Add** produces a visible response. Verify that both scroll buttons move the library selection without a full-screen flash.
3. Add a manual book, close the app, reopen it, and confirm it persists.
4. Import the fixture and verify all three valid rows appear; the blank-title row is skipped.
5. Change progress and status. Confirm the larger text is readable and the labeled Progress, Status, Review, and Rating groups do not overlap. Open both rating dropdowns, verify whole/decimal combinations and the 5-star limit, then close and reopen to verify persistence. Confirm that Tags/Themes-tropes is no longer displayed.
6. Drag the library, Sync preview, and review box in both directions and confirm that releasing a drag does not open a row or button. In the library and review box, confirm that nothing refreshes while your finger moves and that release causes one non-flashing refresh bounded to that area, not a full-screen flash. Stop if the refresh behavior causes discomfort. Open a long review and scroll it. Tap **Edit review**, advance through paragraphs with OK, and finish with keyboard Cancel; confirm that there is no visible line list or counter. Test **Clear** then **Cancel** to restore the original, **Clear** then **Save** to empty it, and an edited review followed by **Save** and reopening.
7. Import the same fixture again and confirm newer local values, reviews, and PocketBook link fields are preserved.
8. Search by title, author, and ISBN; clear the search and try every sort order, confirming that each selected row opens the correct book.
9. Open and resume the app without tapping **Sync**; confirm that no scan or sync preview starts.
10. Tap **Sync**, review the detected additions/updates/missing rows, then choose **Cancel**. Confirm that nothing changed.
11. Run **Sync** again and choose **Apply sync** with every missing-book box unticked. Confirm the expected local additions/progress changes and that every missing record remains.
12. Only after another backup, use a disposable test record to verify one ticked deletion. Confirm that only the app's local record is erased; the PocketBook book and library database must remain unchanged.
13. Close and reopen the app to verify sync results persist and that no automatic scan occurs.
14. Export both CSV files and open the full backup with the host CLI's `list` command to verify local progress, reviews, tags, and PocketBook link fields survive. Confirm that `storygraph-import.csv` has all 24 headings in the official order, including `Book Id`, `Author l-f`, `Bookshelves`, and `My Review`, and that no required `Author` cell is blank.
15. Test touch and hardware Back/Home/Menu/OK behavior. Only then test a copy of a personal StoryGraph export and a StoryGraph import preview, including whether its importer accepts your fractional ratings and multiline plain-text reviews.
16. Only if installing the optional icon, back up `view.json`, follow `dist/icons/README.md`, and verify both normal and focused icons after restarting. Restore the backup if the launcher errors or the icon is incorrect.

If the binary does not launch or the firmware database format is rejected, delete the app binary and use a build linked against the exact staged `U710_6.11.2124` firmware libraries. Do not replace firmware files. Physical Era Lite testing is still required for the actual explorer schema, WAL behavior, progress values, InkView layout, refresh comfort/ghosting, and launcher-icon compatibility.

## License

MIT. See `LICENSE`. Bundled SQLite is in the public domain; see `vendor/sqlite/README.md`.
