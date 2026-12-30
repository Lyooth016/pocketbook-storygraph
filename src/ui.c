#define _GNU_SOURCE
#include "ui.h"

#include "csv.h"
#include "model.h"
#include "pocketbook.h"
#include "storage.h"
#include "storygraph.h"
#include "view.h"

#include <inkview.h>

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define UI_PATH_MAX 1024
#define UI_NAME_MAX 256
#define UI_MAX_CSV_FILES 32
#define UI_MAX_DIRECTORIES 64
#define UI_TITLE_HEIGHT 92
#define UI_ROW_HEIGHT 112
#define UI_TOOLBAR_HEIGHT 96
#define UI_SYNC_HEADER_HEIGHT 150
#define UI_SYNC_ROW_HEIGHT 104
#define UI_MAIN_BUTTON_COUNT 6

typedef struct {
    int x;
    int y;
    int w;
    int h;
} UiRect;

typedef enum {
    SCREEN_LIBRARY,
    SCREEN_DETAIL,
    SCREEN_SYNC
} Screen;

typedef enum {
    SYNC_ROW_ADDED,
    SYNC_ROW_UPDATED,
    SYNC_ROW_MISSING
} SyncRowType;

typedef enum {
    PICK_IMPORT,
    PICK_EXPORT
} PickerMode;

typedef enum {
    ADD_TITLE,
    ADD_AUTHOR
} AddStage;

static Library library;
static LibraryView view;
static ViewSortMode sort_mode;
static Screen screen;
static size_t selected_book;
static size_t top_book;
static ifont *title_font;
static ifont *body_font;
static ifont *small_font;
static ifont *bold_font;
static char dialog_text[512];
static char message_text[512];
static char picker_directory[UI_PATH_MAX];
static char selected_directory[UI_PATH_MAX];
static PickerMode picker_mode;
static char csv_names[UI_MAX_CSV_FILES][UI_NAME_MAX];
static int csv_name_count;
static imenu csv_menu[UI_MAX_CSV_FILES + 1];
static char directory_names[UI_MAX_DIRECTORIES][UI_NAME_MAX];
static int directory_name_count;
static imenu directory_menu[UI_MAX_DIRECTORIES + 4];
static char keyboard_buffer[512];
static char new_title[UI_NAME_MAX];
static char search_query[UI_NAME_MAX];
static imenu sort_menu[VIEW_SORT_COUNT + 1];
static AddStage add_stage;
static PocketBookLibrary pocketbook_library;
static PocketBookSyncPlan sync_plan;
static unsigned char *sync_delete_missing;
static size_t sync_top;
static size_t sync_selected;
static int sync_active;

static const char storage_path[] = CONFIGPATH "/pocketbook-storygraph/library.csv";

static void draw_sync(void);

static int is_blank(const char *text)
{
    while (*text != '\0') {
        if (!isspace((unsigned char)*text)) {
            return 0;
        }
        ++text;
    }
    return 1;
}

static int inside(UiRect rect, int x, int y)
{
    return x >= rect.x && y >= rect.y && x < rect.x + rect.w && y < rect.y + rect.h;
}

static void show_message(int icon, const char *title, const char *text)
{
    if (text != message_text) {
        snprintf(message_text, sizeof(message_text), "%s", text);
    }
    Message(icon, title, message_text, 3500);
}

static void show_error(const char *text)
{
    show_message(ICON_ERROR, "PocketBook StoryGraph", text);
}

static void clear_sync(void)
{
    free(sync_delete_missing);
    sync_delete_missing = NULL;
    pocketbook_sync_plan_free(&sync_plan);
    pocketbook_library_free(&pocketbook_library);
    sync_top = 0;
    sync_selected = 0;
    sync_active = 0;
}

static int save_library(void)
{
    char error[256];
    if (storage_save(storage_path, &library, error, sizeof(error)) != 0) {
        show_error(error);
        return -1;
    }
    return 0;
}

static UiRect main_button_rect(int index)
{
    int width = ScreenWidth();
    int height = ScreenHeight();
    int margin = width / 16;
    int gap = 6;
    int available = width - 2 * margin;
    UiRect rect;
    rect.w = (available - (UI_MAIN_BUTTON_COUNT - 1) * gap) / UI_MAIN_BUTTON_COUNT;
    rect.h = 64;
    rect.x = margin + index * (rect.w + gap);
    rect.y = height - 16 - rect.h;
    return rect;
}

static UiRect detail_button_rect(int index)
{
    int width = ScreenWidth();
    int height = ScreenHeight();
    int margin = width / 16;
    int gap = 12;
    int available = width - 2 * margin;
    int row = index / 2;
    UiRect rect;
    rect.h = 62;
    if (index == 4) {
        row = 2;
        rect.x = margin;
        rect.w = available;
    } else {
        rect.w = (available - gap) / 2;
        rect.x = margin + (index % 2) * (rect.w + gap);
    }
    rect.y = height - margin - (3 - row) * rect.h - (2 - row) * gap;
    return rect;
}

static void draw_button(UiRect rect, const char *label)
{
    FillArea(rect.x, rect.y, rect.w, rect.h, LGRAY);
    DrawRect(rect.x, rect.y, rect.w, rect.h, BLACK);
    SetFont(body_font, BLACK);
    DrawTextRect(rect.x + 6, rect.y + 4, rect.w - 12, rect.h - 8, label, ALIGN_CENTER | VALIGN_MIDDLE | ALIGN_FIT);
}

static int visible_rows(void)
{
    int rows = (ScreenHeight() - UI_TITLE_HEIGHT - UI_TOOLBAR_HEIGHT) / UI_ROW_HEIGHT;
    if (rows < 1) {
        return 1;
    }
    if (rows > 12) {
        return 12;
    }
    return rows;
}

static int selected_position(size_t *position)
{
    size_t index;
    for (index = 0; index < view.count; ++index) {
        if (view.indices[index] == selected_book) {
            *position = index;
            return 1;
        }
    }
    return 0;
}

static void draw_library(void)
{
    int width = ScreenWidth();
    int margin = width / 16;
    int visible = visible_rows();
    int row;
    size_t max_top;
    size_t position;
    static const char *const labels[] = {"Sync", "Search", "Sort", "Import", "Export", "Add"};

    if (library_view_rebuild(&view, &library, sort_mode, search_query) != 0) {
        show_error("Out of memory while building the library view");
        return;
    }
    if (view.count == 0) {
        selected_book = 0;
        top_book = 0;
    } else {
        if (!selected_position(&position)) {
            selected_book = view.indices[0];
            position = 0;
        }
        if (position < top_book) {
            top_book = position;
        }
        if (position >= top_book + (size_t)visible) {
            top_book = position - (size_t)visible + 1;
        }
        max_top = view.count > (size_t)visible ? view.count - (size_t)visible : 0;
        if (top_book > max_top) {
            top_book = max_top;
        }
    }

    ClearScreen();
    SetFont(title_font, BLACK);
    if (search_query[0] == '\0') {
        DrawTextRect(margin, 14, width - 2 * margin, 46, "StoryGraph", ALIGN_LEFT | VALIGN_MIDDLE | ALIGN_FIT);
    } else {
        snprintf(dialog_text, sizeof(dialog_text), "Search: %s", search_query);
        DrawTextRect(margin, 14, width - 2 * margin, 46, dialog_text, ALIGN_LEFT | VALIGN_MIDDLE | ALIGN_FIT);
    }
    SetFont(small_font, DGRAY);
    snprintf(dialog_text, sizeof(dialog_text), "%lu of %lu books - %s",
             (unsigned long)view.count,
             (unsigned long)library.count,
             view_sort_label(sort_mode));
    DrawTextRect(margin, 60, width - 2 * margin, 24, dialog_text, ALIGN_LEFT | VALIGN_MIDDLE | ALIGN_FIT);
    DrawLine(margin, UI_TITLE_HEIGHT - 4, width - margin, UI_TITLE_HEIGHT - 4, BLACK);

    if (library.count == 0) {
        SetFont(body_font, DGRAY);
        DrawTextRect(margin, UI_TITLE_HEIGHT + 40, width - 2 * margin, 190,
                     "Import a StoryGraph CSV, add a book, or tap Sync.\n\nPocketBook is scanned only when you tap Sync.",
                     ALIGN_LEFT | VALIGN_TOP);
    } else if (view.count == 0) {
        SetFont(body_font, DGRAY);
        DrawTextRect(margin, UI_TITLE_HEIGHT + 40, width - 2 * margin, 190,
                     "No books match your search.\n\nOpen Search and clear the text to show all books.",
                     ALIGN_LEFT | VALIGN_TOP);
    } else {
        for (row = 0; row < visible && top_book + (size_t)row < view.count; ++row) {
            size_t index = view.indices[top_book + (size_t)row];
            const Book *book = &library.books[index];
            int y = UI_TITLE_HEIGHT + row * UI_ROW_HEIGHT;
            int selected = index == selected_book;
            if (selected) {
                FillArea(margin, y, width - 2 * margin, UI_ROW_HEIGHT - 4, LGRAY);
            }
            DrawRect(margin, y, width - 2 * margin, UI_ROW_HEIGHT - 4, selected ? BLACK : LGRAY);
            SetFont(bold_font, BLACK);
            DrawTextRect(margin + 12, y + 7, width - 2 * margin - 24, 40,
                         book_get(book, BOOK_TITLE), ALIGN_LEFT | VALIGN_TOP | ALIGN_FIT);
            SetFont(small_font, DGRAY);
            DrawTextRect(margin + 12, y + 49, width - 2 * margin - 24, 28,
                         book_get(book, BOOK_AUTHORS), ALIGN_LEFT | VALIGN_TOP | ALIGN_FIT);
            DrawTextRect(margin + 12, y + 80, (width - 2 * margin) / 2, 24,
                         book_status_shelf(book), ALIGN_LEFT | VALIGN_MIDDLE | ALIGN_FIT);
            snprintf(dialog_text, sizeof(dialog_text), "%d%%", book_progress(book));
            DrawTextRect(margin + (width - 2 * margin) / 2, y + 80, (width - 2 * margin) / 2 - 12, 24,
                         dialog_text, ALIGN_RIGHT | VALIGN_MIDDLE);
        }
    }

    for (row = 0; row < UI_MAIN_BUTTON_COUNT; ++row) {
        draw_button(main_button_rect(row), labels[row]);
    }
    FullUpdate();
}

static void draw_detail(void)
{
    int width = ScreenWidth();
    int height = ScreenHeight();
    int margin = width / 16;
    int progress;
    int bar_width = width - 2 * margin;
    const Book *book;
    static const char *const labels[] = {"-5%", "+5%", "Status", "Rating", "Back"};
    int index;

    if (selected_book >= library.count) {
        screen = SCREEN_LIBRARY;
        draw_library();
        return;
    }
    book = &library.books[selected_book];
    progress = book_progress(book);
    ClearScreen();
    SetFont(title_font, BLACK);
    DrawTextRect(margin, 18, width - 2 * margin, 88, book_get(book, BOOK_TITLE), ALIGN_LEFT | VALIGN_TOP | ALIGN_FIT);
    SetFont(body_font, DGRAY);
    DrawTextRect(margin, 112, width - 2 * margin, 42, book_get(book, BOOK_AUTHORS), ALIGN_LEFT | VALIGN_TOP | ALIGN_FIT);
    SetFont(bold_font, BLACK);
    snprintf(dialog_text, sizeof(dialog_text), "Status: %s", book_status_shelf(book));
    DrawTextRect(margin, 172, width - 2 * margin, 36, dialog_text, ALIGN_LEFT | VALIGN_MIDDLE);

    DrawRect(margin, 224, bar_width, 30, BLACK);
    if (progress > 0) {
        FillArea(margin + 2, 226, (bar_width - 4) * progress / 100, 26, LGRAY);
    }
    SetFont(body_font, BLACK);
    snprintf(dialog_text, sizeof(dialog_text), "Progress: %d%%", progress);
    DrawTextRect(margin, 264, width - 2 * margin, 34, dialog_text, ALIGN_LEFT | VALIGN_MIDDLE);
    snprintf(dialog_text, sizeof(dialog_text), "Rating: %.2f / 5", book_rating(book));
    DrawTextRect(margin, 308, width - 2 * margin, 34, dialog_text, ALIGN_LEFT | VALIGN_MIDDLE);
    SetFont(small_font, DGRAY);
    snprintf(dialog_text, sizeof(dialog_text), "Last read: %s",
             book_get(book, BOOK_LAST_DATE_READ)[0] == '\0' ? "-" : book_get(book, BOOK_LAST_DATE_READ));
    DrawTextRect(margin, 352, width - 2 * margin, 30, dialog_text, ALIGN_LEFT | VALIGN_MIDDLE);
    snprintf(dialog_text, sizeof(dialog_text), "Tags: %s",
             book_get(book, BOOK_TAGS)[0] == '\0' ? "-" : book_get(book, BOOK_TAGS));
    DrawTextRect(margin, 392, width - 2 * margin, 64, dialog_text, ALIGN_LEFT | VALIGN_TOP | ALIGN_FIT);

    for (index = 0; index < 5; ++index) {
        draw_button(detail_button_rect(index), labels[index]);
    }
    (void)height;
    FullUpdate();
}

static size_t sync_total_rows(void)
{
    return sync_plan.added_count + sync_plan.updated_count + sync_plan.missing_count;
}

static int sync_visible_rows(void)
{
    int rows = (ScreenHeight() - UI_SYNC_HEADER_HEIGHT - UI_TOOLBAR_HEIGHT) / UI_SYNC_ROW_HEIGHT;
    if (rows < 1) {
        return 1;
    }
    if (rows > 10) {
        return 10;
    }
    return rows;
}

static void sync_row_at(size_t position, SyncRowType *type, size_t *index, size_t *missing_index)
{
    *missing_index = 0;
    if (position < sync_plan.added_count) {
        *type = SYNC_ROW_ADDED;
        *index = sync_plan.added[position];
    } else if (position < sync_plan.added_count + sync_plan.updated_count) {
        *type = SYNC_ROW_UPDATED;
        *index = sync_plan.updated[position - sync_plan.added_count];
    } else {
        *type = SYNC_ROW_MISSING;
        *missing_index = position - sync_plan.added_count - sync_plan.updated_count;
        *index = sync_plan.missing[*missing_index];
    }
}

static UiRect sync_button_rect(int index)
{
    int width = ScreenWidth();
    int height = ScreenHeight();
    int margin = width / 16;
    int gap = 12;
    int available = width - 2 * margin;
    UiRect rect;
    rect.w = (available - gap) / 2;
    rect.h = 64;
    rect.x = margin + index * (rect.w + gap);
    rect.y = height - 16 - rect.h;
    return rect;
}

static void draw_sync(void)
{
    int width = ScreenWidth();
    int margin = width / 16;
    int visible = sync_visible_rows();
    size_t total = sync_total_rows();
    size_t max_top = total > (size_t)visible ? total - (size_t)visible : 0;
    int row;
    static const char *const labels[] = {"Cancel", "Apply sync"};
    if (!sync_active) {
        screen = SCREEN_LIBRARY;
        draw_library();
        return;
    }
    if (sync_selected >= total && total > 0) {
        sync_selected = total - 1;
    }
    if (sync_top > max_top) {
        sync_top = max_top;
    }
    ClearScreen();
    SetFont(title_font, BLACK);
    DrawTextRect(margin, 10, width - 2 * margin, 42, "PocketBook sync",
                 ALIGN_LEFT | VALIGN_MIDDLE | ALIGN_FIT);
    SetFont(small_font, DGRAY);
    snprintf(dialog_text, sizeof(dialog_text), "%lu new, %lu updated, %lu missing",
             (unsigned long)sync_plan.added_count,
             (unsigned long)sync_plan.updated_count,
             (unsigned long)sync_plan.missing_count);
    DrawTextRect(margin, 54, width - 2 * margin, 24, dialog_text,
                 ALIGN_LEFT | VALIGN_MIDDLE | ALIGN_FIT);
    DrawTextRect(margin, 82, width - 2 * margin, 24,
                 "Tick missing books only if you want to erase their local app data.",
                 ALIGN_LEFT | VALIGN_MIDDLE | ALIGN_FIT);
    DrawTextRect(margin, 110, width - 2 * margin, 24,
                 "Missing means absent from this scan, not proven deleted.",
                 ALIGN_LEFT | VALIGN_MIDDLE | ALIGN_FIT);
    DrawLine(margin, UI_SYNC_HEADER_HEIGHT - 6, width - margin, UI_SYNC_HEADER_HEIGHT - 6, BLACK);
    if (total == 0) {
        SetFont(body_font, DGRAY);
        DrawTextRect(margin, UI_SYNC_HEADER_HEIGHT + 40, width - 2 * margin, 160,
                     "PocketBook library is already up to date.\nNo changes to apply.",
                     ALIGN_LEFT | VALIGN_TOP | ALIGN_FIT);
    } else {
        for (row = 0; row < visible && sync_top + (size_t)row < total; ++row) {
            size_t position = sync_top + (size_t)row;
            size_t index;
            size_t missing_index;
            size_t pb_index;
            int y = UI_SYNC_HEADER_HEIGHT + row * UI_SYNC_ROW_HEIGHT;
            int selected = position == sync_selected;
            int progress;
            SyncRowType type;
            const char *title;
            const char *detail = "";
            sync_row_at(position, &type, &index, &missing_index);
            if (selected) {
                FillArea(margin, y, width - 2 * margin, UI_SYNC_ROW_HEIGHT - 4, LGRAY);
            }
            DrawRect(margin, y, width - 2 * margin, UI_SYNC_ROW_HEIGHT - 4,
                     selected ? BLACK : LGRAY);
            if (type == SYNC_ROW_ADDED) {
                const PocketBookBook *pb = &pocketbook_library.books[index];
                title = pb->title[0] != '\0' ? pb->title : pb->path;
                progress = pocketbook_book_progress(pb);
                if (progress >= 0) {
                    snprintf(dialog_text, sizeof(dialog_text), "Add to app - %d%%", progress);
                    detail = dialog_text;
                } else {
                    detail = "Add to app - progress unknown";
                }
            } else {
                const Book *book = &library.books[index];
                title = book_get(book, BOOK_TITLE);
                if (type == SYNC_ROW_UPDATED) {
                    pb_index = sync_plan.local_to_pb[index];
                    progress = pocketbook_book_progress(&pocketbook_library.books[pb_index]);
                    if (progress >= 0) {
                        snprintf(dialog_text, sizeof(dialog_text), "Progress: %d%% -> %d%%",
                                 book_progress(book), progress);
                        detail = dialog_text;
                    } else {
                        detail = "Update PocketBook link and metadata";
                    }
                } else {
                    detail = "Delete local record? Not found in latest scan.";
                }
            }
            SetFont(bold_font, BLACK);
            if (type == SYNC_ROW_MISSING) {
                int checked = sync_delete_missing != NULL && sync_delete_missing[missing_index];
                DrawRect(margin + 12, y + 12, 28, 28, BLACK);
                if (checked) {
                    FillArea(margin + 17, y + 17, 18, 18, BLACK);
                }
            } else {
                DrawTextRect(margin + 10, y + 7, 34, 36, type == SYNC_ROW_ADDED ? "+" : "~",
                             ALIGN_CENTER | VALIGN_MIDDLE);
            }
            DrawTextRect(margin + 52, y + 7, width - 2 * margin - 64, 38, title,
                         ALIGN_LEFT | VALIGN_TOP | ALIGN_FIT);
            SetFont(small_font, DGRAY);
            DrawTextRect(margin + 52, y + 50, width - 2 * margin - 64, 42, detail,
                         ALIGN_LEFT | VALIGN_TOP | ALIGN_FIT);
        }
    }
    for (row = 0; row < 2; ++row) {
        draw_button(sync_button_rect(row), labels[row]);
    }
    FullUpdate();
}

static void move_sync_selection(int delta)
{
    size_t total = sync_total_rows();
    int visible = sync_visible_rows();
    if (total == 0) {
        return;
    }
    if (sync_selected >= total) {
        sync_selected = total - 1;
    }
    if (delta < 0) {
        size_t amount = (size_t)(-delta);
        sync_selected = amount > sync_selected ? 0 : sync_selected - amount;
    } else {
        sync_selected += (size_t)delta;
        if (sync_selected >= total) {
            sync_selected = total - 1;
        }
    }
    if (sync_selected < sync_top) {
        sync_top = sync_selected;
    }
    if (sync_selected >= sync_top + (size_t)visible) {
        sync_top = sync_selected - (size_t)visible + 1;
    }
    draw_sync();
}

static void toggle_sync_missing(void)
{
    SyncRowType type;
    size_t index;
    size_t missing_index;
    if (sync_selected >= sync_total_rows()) {
        return;
    }
    sync_row_at(sync_selected, &type, &index, &missing_index);
    if (type == SYNC_ROW_MISSING && sync_delete_missing != NULL) {
        sync_delete_missing[missing_index] = (unsigned char)!sync_delete_missing[missing_index];
        draw_sync();
    }
}

static void start_sync(void)
{
    char error[256];
    int failed = 0;
    clear_sync();
    ShowHourglassForce();
    if (pocketbook_library_load(POCKETBOOK_EXPLORER_DB, &pocketbook_library,
                                error, sizeof(error)) != 0) {
        failed = 1;
    } else if (pocketbook_sync_plan_build(&library, &pocketbook_library,
                                          &sync_plan, error, sizeof(error)) != 0) {
        failed = 1;
    } else if (sync_plan.missing_count > 0) {
        sync_delete_missing = calloc(sync_plan.missing_count, sizeof(*sync_delete_missing));
        if (sync_delete_missing == NULL) {
            snprintf(error, sizeof(error), "Out of memory while preparing the sync preview");
            failed = 1;
        }
    }
    HideHourglass();
    if (failed) {
        show_error(error);
        clear_sync();
        return;
    }
    sync_active = 1;
    sync_top = 0;
    sync_selected = 0;
    screen = SCREEN_SYNC;
    draw_sync();
}

static void cancel_sync(void)
{
    clear_sync();
    screen = SCREEN_LIBRARY;
    draw_library();
}

static void apply_sync(void)
{
    Library updated;
    char error[256];
    size_t index;
    size_t deleted = 0;
    size_t added = sync_plan.added_count;
    size_t updated_count = sync_plan.updated_count;
    if (!sync_active) {
        return;
    }
    if (sync_total_rows() == 0) {
        cancel_sync();
        show_message(ICON_INFORMATION, "PocketBook sync", "No changes to apply");
        return;
    }
    if (library_clone(&updated, &library) != 0) {
        show_error("Out of memory while preparing PocketBook sync");
        return;
    }
    if (pocketbook_sync_apply(&updated, &pocketbook_library, &sync_plan,
                              sync_delete_missing, error, sizeof(error)) != 0) {
        library_free(&updated);
        show_error(error);
        return;
    }
    if (storage_save(storage_path, &updated, error, sizeof(error)) != 0) {
        library_free(&updated);
        show_error(error);
        return;
    }
    for (index = 0; index < sync_plan.missing_count; ++index) {
        if (sync_delete_missing != NULL && sync_delete_missing[index]) {
            ++deleted;
        }
    }
    library_free(&library);
    library = updated;
    clear_sync();
    screen = SCREEN_LIBRARY;
    selected_book = 0;
    top_book = 0;
    draw_library();
    snprintf(dialog_text, sizeof(dialog_text), "%lu added, %lu updated, %lu deleted",
             (unsigned long)added, (unsigned long)updated_count, (unsigned long)deleted);
    show_message(ICON_INFORMATION, "Sync complete", dialog_text);
}

static void sync_pointer(int x, int y)
{
    int index;
    int row;
    size_t position;
    SyncRowType type;
    size_t book_index;
    size_t missing_index;
    for (index = 0; index < 2; ++index) {
        if (inside(sync_button_rect(index), x, y)) {
            if (index == 0) {
                cancel_sync();
            } else {
                apply_sync();
            }
            return;
        }
    }
    if (y < UI_SYNC_HEADER_HEIGHT || y >= ScreenHeight() - UI_TOOLBAR_HEIGHT) {
        return;
    }
    row = (y - UI_SYNC_HEADER_HEIGHT) / UI_SYNC_ROW_HEIGHT;
    if (row >= sync_visible_rows()) {
        return;
    }
    position = sync_top + (size_t)row;
    if (position >= sync_total_rows()) {
        return;
    }
    sync_selected = position;
    sync_row_at(position, &type, &book_index, &missing_index);
    if (type == SYNC_ROW_MISSING && sync_delete_missing != NULL) {
        sync_delete_missing[missing_index] = (unsigned char)!sync_delete_missing[missing_index];
    }
    draw_sync();
}

static void draw(void)
{
    if (screen == SCREEN_DETAIL) {
        draw_detail();
    } else if (screen == SCREEN_SYNC) {
        draw_sync();
    } else {
        draw_library();
    }
}

static void move_selection(int delta)
{
    int visible;
    size_t position;
    if (view.count == 0) {
        return;
    }
    if (!selected_position(&position)) {
        position = 0;
    }
    if (delta < 0) {
        size_t amount = (size_t)(-delta);
        position = amount > position ? 0 : position - amount;
    } else {
        position += (size_t)delta;
        if (position >= view.count) {
            position = view.count - 1;
        }
    }
    selected_book = view.indices[position];
    visible = visible_rows();
    if (position < top_book) {
        top_book = position;
    }
    if (position >= top_book + (size_t)visible) {
        top_book = position - (size_t)visible + 1;
    }
    draw_library();
}

static void update_selected(int operation)
{
    Book *book;
    int result;
    if (selected_book >= library.count) {
        return;
    }
    book = &library.books[selected_book];
    if (operation == 0) {
        result = book_set_progress(book, book_progress(book) - 5);
    } else if (operation == 1) {
        result = book_set_progress(book, book_progress(book) + 5);
    } else if (operation == 2) {
        result = book_cycle_status(book);
    } else {
        result = book_cycle_rating(book);
    }
    if (result != 0) {
        show_error("Out of memory while updating the book");
        return;
    }
    if (save_library() == 0) {
        draw_detail();
    }
}

static void sort_selected(int index)
{
    if (index < 0 || index >= VIEW_SORT_COUNT) {
        return;
    }
    sort_mode = (ViewSortMode)index;
    top_book = 0;
    draw_library();
}

static void start_sort(void)
{
    int index;
    memset(sort_menu, 0, sizeof(sort_menu));
    for (index = 0; index < VIEW_SORT_COUNT; ++index) {
        sort_menu[index].type = ITEM_ACTIVE;
        sort_menu[index].index = (short)index;
        sort_menu[index].text = (char *)view_sort_label((ViewSortMode)index);
        sort_menu[index].submenu = NULL;
    }
    OpenMenu(sort_menu, (int)sort_mode, 0, 0, sort_selected);
}

static void search_keyboard(char *text)
{
    char *start;
    char *end;
    if (text == NULL) {
        return;
    }
    snprintf(search_query, sizeof(search_query), "%s", text);
    start = search_query;
    while (isspace((unsigned char)*start)) {
        ++start;
    }
    if (start != search_query) {
        memmove(search_query, start, strlen(start) + 1);
    }
    end = search_query + strlen(search_query);
    while (end > search_query && isspace((unsigned char)end[-1])) {
        --end;
    }
    *end = '\0';
    top_book = 0;
    draw_library();
}

static void start_search(void)
{
    snprintf(keyboard_buffer, sizeof(keyboard_buffer), "%s", search_query);
    OpenKeyboard("Search title, author, or ISBN", keyboard_buffer, sizeof(keyboard_buffer), KBD_NORMAL, search_keyboard);
}

static int csv_extension(const char *name)
{
    size_t length = strlen(name);
    const char *extension;
    if (length < 5) {
        return 0;
    }
    extension = name + length - 4;
    return extension[0] == '.' &&
           tolower((unsigned char)extension[1]) == 'c' &&
           tolower((unsigned char)extension[2]) == 's' &&
           tolower((unsigned char)extension[3]) == 'v';
}

static int compare_names(const void *left, const void *right)
{
    return strcmp((const char *)left, (const char *)right);
}

static void file_selected(int index);

static void show_csv_files(const char *directory)
{
    DIR *dir = opendir(directory);
    struct dirent *entry;
    int index;
    if (dir == NULL) {
        snprintf(dialog_text, sizeof(dialog_text), "Cannot open %.400s: %.80s", directory, strerror(errno));
        show_error(dialog_text);
        return;
    }
    csv_name_count = 0;
    while ((entry = readdir(dir)) != NULL && csv_name_count < UI_MAX_CSV_FILES) {
        if (entry->d_name[0] != '.' && csv_extension(entry->d_name)) {
            snprintf(csv_names[csv_name_count], UI_NAME_MAX, "%s", entry->d_name);
            ++csv_name_count;
        }
    }
    closedir(dir);
    if (csv_name_count == 0) {
        show_message(ICON_INFORMATION, "No CSV files", "Choose a folder containing a StoryGraph CSV export.");
        return;
    }
    qsort(csv_names, (size_t)csv_name_count, UI_NAME_MAX, compare_names);
    memset(csv_menu, 0, sizeof(csv_menu));
    for (index = 0; index < csv_name_count; ++index) {
        csv_menu[index].type = ITEM_ACTIVE;
        csv_menu[index].index = (short)index;
        csv_menu[index].text = csv_names[index];
        csv_menu[index].submenu = NULL;
    }
    OpenMenu(csv_menu, 0, 0, 0, file_selected);
}

static void import_csv(int index)
{
    char path[UI_PATH_MAX];
    char error[256];
    CsvTable table;
    StorygraphImportResult result;
    int failed = 0;
    if (index < 0 || index >= csv_name_count) {
        return;
    }
    {
        int written = snprintf(path, sizeof(path), "%s/%s", selected_directory, csv_names[index]);
        if (written < 0 || (size_t)written >= sizeof(path)) {
            show_error("The CSV file path is too long");
            return;
        }
    }
    csv_table_init(&table);
    if (csv_parse_file(path, &table, error, sizeof(error)) != 0) {
        show_error(error);
        failed = 1;
    } else if (storygraph_import(&library, &table, &result, error, sizeof(error)) != 0) {
        show_error(error);
        failed = 1;
    } else if (save_library() != 0) {
        failed = 1;
    }
    csv_table_free(&table);
    if (failed) {
        return;
    }
    selected_book = 0;
    top_book = 0;
    screen = SCREEN_LIBRARY;
    draw_library();
    snprintf(dialog_text, sizeof(dialog_text), "%lu added, %lu updated, %lu skipped",
             (unsigned long)result.added,
             (unsigned long)result.updated,
             (unsigned long)result.skipped);
    show_message(ICON_INFORMATION, "Import complete", dialog_text);
}

static void file_selected(int index)
{
    import_csv(index);
}

static void export_csv(const char *directory)
{
    char import_path[UI_PATH_MAX];
    char backup_path[UI_PATH_MAX];
    char error[256];
    CsvTable table;
    int failed = 0;
    snprintf(import_path, sizeof(import_path), "%s/storygraph-import.csv", directory);
    snprintf(backup_path, sizeof(backup_path), "%s/pocketbook-library-backup.csv", directory);
    csv_table_init(&table);
    if (storygraph_export_import(&library, &table, error, sizeof(error)) != 0 ||
        csv_write_file(import_path, &table, error, sizeof(error)) != 0) {
        show_error(error);
        failed = 1;
    }
    csv_table_free(&table);
    csv_table_init(&table);
    if (!failed && (storygraph_export_backup(&library, &table, error, sizeof(error)) != 0 ||
                    csv_write_file(backup_path, &table, error, sizeof(error)) != 0)) {
        show_error(error);
        failed = 1;
    }
    csv_table_free(&table);
    if (!failed) {
        show_message(ICON_INFORMATION, "Export complete", "storygraph-import.csv\npocketbook-library-backup.csv");
    }
}

static void directory_chosen(char *path)
{
    if (path == NULL || path[0] == '\0') {
        return;
    }
    snprintf(selected_directory, sizeof(selected_directory), "%s", path);
    if (picker_mode == PICK_IMPORT) {
        show_csv_files(path);
    } else {
        export_csv(path);
    }
}

static int load_directory_names(void)
{
    DIR *directory = opendir(picker_directory);
    struct dirent *entry;
    if (directory == NULL) {
        snprintf(dialog_text, sizeof(dialog_text), "Cannot open %.400s: %.80s", picker_directory, strerror(errno));
        show_error(dialog_text);
        return -1;
    }
    directory_name_count = 0;
    while ((entry = readdir(directory)) != NULL && directory_name_count < UI_MAX_DIRECTORIES) {
        char path[UI_PATH_MAX];
        struct stat info;
        int is_directory;
        if (entry->d_name[0] == '.') {
            continue;
        }
        is_directory = entry->d_type == DT_DIR;
        if (entry->d_type == DT_UNKNOWN) {
            int written = snprintf(path, sizeof(path), "%s/%s", picker_directory, entry->d_name);
            if (written < 0 || (size_t)written >= sizeof(path)) {
                continue;
            }
            is_directory = stat(path, &info) == 0 && S_ISDIR(info.st_mode);
        }
        if (is_directory) {
            snprintf(directory_names[directory_name_count], UI_NAME_MAX, "%s", entry->d_name);
            ++directory_name_count;
        }
    }
    closedir(directory);
    qsort(directory_names, (size_t)directory_name_count, UI_NAME_MAX, compare_names);
    return 0;
}

static void show_directory_picker(void);

static void directory_menu_selected(int index)
{
    if (index == 0) {
        directory_chosen(picker_directory);
        return;
    }
    if (index == 1) {
        char *slash;
        if (strcmp(picker_directory, "/") != 0) {
            slash = strrchr(picker_directory, '/');
            if (slash != NULL) {
                if (slash == picker_directory) {
                    picker_directory[1] = '\0';
                } else {
                    *slash = '\0';
                }
            }
        }
        show_directory_picker();
        return;
    }
    if (index >= 2 && index - 2 < directory_name_count) {
        size_t length = strlen(picker_directory);
        int written = snprintf(picker_directory + length, sizeof(picker_directory) - length,
                               "/%s", directory_names[index - 2]);
        if (written < 0 || (size_t)written >= sizeof(picker_directory) - length) {
            show_error("The folder path is too long");
            return;
        }
        show_directory_picker();
    }
}

static void show_directory_picker(void)
{
    int index;
    if (load_directory_names() != 0) {
        return;
    }
    memset(directory_menu, 0, sizeof(directory_menu));
    directory_menu[0].type = ITEM_HEADER;
    directory_menu[0].index = -1;
    directory_menu[0].text = picker_directory;
    directory_menu[1].type = ITEM_ACTIVE;
    directory_menu[1].index = 0;
    directory_menu[1].text = "Use this folder";
    directory_menu[2].type = ITEM_ACTIVE;
    directory_menu[2].index = 1;
    directory_menu[2].text = "..";
    for (index = 0; index < directory_name_count; ++index) {
        directory_menu[index + 3].type = ITEM_ACTIVE;
        directory_menu[index + 3].index = (short)(index + 2);
        directory_menu[index + 3].text = directory_names[index];
    }
    OpenMenu(directory_menu, 1, 0, 0, directory_menu_selected);
}

static void choose_directory(PickerMode mode)
{
    picker_mode = mode;
    snprintf(picker_directory, sizeof(picker_directory), "%s", FLASHDIR);
    show_directory_picker();
}

static void add_keyboard(char *text);

static void start_add_book(void)
{
    add_stage = ADD_TITLE;
    keyboard_buffer[0] = '\0';
    OpenKeyboard("Book title", keyboard_buffer, sizeof(keyboard_buffer), KBD_NORMAL, add_keyboard);
}

static void finish_add_book(const char *authors)
{
    Book book;
    char date[11];
    char error[256];
    size_t existing;
    int failed = 0;
    book_init(&book);
    book_current_date(date);
    if (book_set(&book, BOOK_TITLE, new_title) != 0 ||
        book_set(&book, BOOK_AUTHORS, authors) != 0 ||
        book_set(&book, BOOK_READ_STATUS, "to-read") != 0 ||
        book_set(&book, BOOK_DATE_ADDED, date) != 0 ||
        book_set(&book, BOOK_STAR_RATING, "0") != 0 ||
        book_set(&book, BOOK_READ_COUNT, "0") != 0 ||
        book_set(&book, BOOK_LOCAL_PROGRESS, "0") != 0 ||
        book_set(&book, BOOK_LOCAL_MODIFIED, "1") != 0) {
        show_error("Out of memory while adding the book");
        failed = 1;
    } else if (library_find(&library, &book, &existing)) {
        show_message(ICON_WARNING, "Duplicate book", "A matching title and author already exists.");
        failed = 1;
    } else if (library_add(&library, &book) != 0) {
        show_error("Out of memory while adding the book");
        failed = 1;
    } else if (storage_save(storage_path, &library, error, sizeof(error)) != 0) {
        show_error(error);
        book_free(&library.books[library.count - 1]);
        --library.count;
        failed = 1;
    }
    book_free(&book);
    if (failed) {
        return;
    }
    selected_book = library.count - 1;
    top_book = 0;
    screen = SCREEN_LIBRARY;
    draw_library();
    show_message(ICON_INFORMATION, "Book added", new_title);
}

static void add_keyboard(char *text)
{
    if (text == NULL) {
        return;
    }
    if (add_stage == ADD_TITLE) {
        if (is_blank(text)) {
            show_message(ICON_WARNING, "Title required", "Enter a title for the book.");
            return;
        }
        snprintf(new_title, sizeof(new_title), "%s", text);
        add_stage = ADD_AUTHOR;
        keyboard_buffer[0] = '\0';
        OpenKeyboard("Author", keyboard_buffer, sizeof(keyboard_buffer), KBD_NORMAL, add_keyboard);
    } else {
        if (is_blank(text)) {
            show_message(ICON_WARNING, "Author required", "Enter an author for the book.");
            return;
        }
        finish_add_book(text);
    }
}

static void library_pointer(int x, int y)
{
    int index;
    int row;
    size_t position;
    for (index = 0; index < UI_MAIN_BUTTON_COUNT; ++index) {
        if (inside(main_button_rect(index), x, y)) {
            if (index == 0) {
                start_sync();
            } else if (index == 1) {
                start_search();
            } else if (index == 2) {
                start_sort();
            } else if (index == 3) {
                choose_directory(PICK_IMPORT);
            } else if (index == 4) {
                choose_directory(PICK_EXPORT);
            } else {
                start_add_book();
            }
            return;
        }
    }
    if (y < UI_TITLE_HEIGHT || y >= ScreenHeight() - UI_TOOLBAR_HEIGHT || view.count == 0) {
        return;
    }
    row = (y - UI_TITLE_HEIGHT) / UI_ROW_HEIGHT;
    if (row >= visible_rows()) {
        return;
    }
    position = top_book + (size_t)row;
    if (position < view.count) {
        selected_book = view.indices[position];
        screen = SCREEN_DETAIL;
        draw_detail();
    }
}

static void detail_pointer(int x, int y)
{
    int index;
    for (index = 0; index < 5; ++index) {
        if (inside(detail_button_rect(index), x, y)) {
            if (index == 4) {
                screen = SCREEN_LIBRARY;
                draw_library();
            } else {
                update_selected(index);
            }
            return;
        }
    }
}

static int handle_keypress(int key)
{
    if (key == IV_KEY_POWER) {
        return 0;
    }
    if (key == IV_KEY_HOME) {
        CloseApp();
        return 1;
    }
    if (key == IV_KEY_BACK) {
        if (screen == SCREEN_DETAIL) {
            screen = SCREEN_LIBRARY;
            draw_library();
        } else if (screen == SCREEN_SYNC) {
            cancel_sync();
        } else {
            CloseApp();
        }
        return 1;
    }
    if (screen == SCREEN_SYNC) {
        if (key == IV_KEY_UP || key == IV_KEY_PREV) {
            move_sync_selection(-1);
            return 1;
        }
        if (key == IV_KEY_DOWN || key == IV_KEY_NEXT) {
            move_sync_selection(1);
            return 1;
        }
        if (key == IV_KEY_OK) {
            toggle_sync_missing();
            return 1;
        }
        return 0;
    }
    if (screen == SCREEN_LIBRARY) {
        if (key == IV_KEY_UP || key == IV_KEY_PREV) {
            move_selection(-1);
            return 1;
        }
        if (key == IV_KEY_DOWN || key == IV_KEY_NEXT) {
            move_selection(1);
            return 1;
        }
        if (key == IV_KEY_MENU) {
            start_sort();
            return 1;
        }
        if (key == IV_KEY_OK && view.count > 0) {
            screen = SCREEN_DETAIL;
            draw_detail();
            return 1;
        }
        return 0;
    }
    if (key == IV_KEY_MINUS || key == IV_KEY_LEFT) {
        update_selected(0);
        return 1;
    }
    if (key == IV_KEY_PLUS || key == IV_KEY_RIGHT) {
        update_selected(1);
        return 1;
    }
    if (key == IV_KEY_OK) {
        update_selected(2);
        return 1;
    }
    return 0;
}

static int main_handler(int type, int par1, int par2)
{
    char error[256];
    switch (type) {
    case EVT_INIT:
        if (MultitaskingSupported()) {
            SetActiveTask(GetCurrentTask(), 0);
        }
        SetPanelType(PANEL_DISABLED);
        title_font = OpenFont(DEFAULTFONTB, 38, 1);
        body_font = OpenFont(DEFAULTFONT, 27, 1);
        small_font = OpenFont(DEFAULTFONT, 21, 1);
        bold_font = OpenFont(DEFAULTFONTB, 25, 1);
        library_init(&library);
        library_view_init(&view);
        pocketbook_library_init(&pocketbook_library);
        pocketbook_sync_plan_init(&sync_plan);
        sync_delete_missing = NULL;
        sync_top = 0;
        sync_selected = 0;
        sync_active = 0;
        sort_mode = VIEW_SORT_LATEST_ADDED;
        search_query[0] = '\0';
        screen = SCREEN_LIBRARY;
        selected_book = 0;
        top_book = 0;
        if (storage_load(storage_path, &library, error, sizeof(error)) != 0) {
            show_error(error);
        }
        return 1;

    case EVT_SHOW:
    case EVT_REPAINT:
        draw();
        return 1;

    case EVT_POINTERDOWN:
    case EVT_POINTERCANCEL:
        return 1;

    case EVT_POINTERUP:
        if (screen == SCREEN_DETAIL) {
            detail_pointer(par1, par2);
        } else if (screen == SCREEN_SYNC) {
            sync_pointer(par1, par2);
        } else {
            library_pointer(par1, par2);
        }
        return 1;

    case EVT_KEYPRESS:
        return handle_keypress(par1);

    case EVT_EXIT:
        clear_sync();
        library_view_free(&view);
        library_free(&library);
        if (title_font != NULL) {
            CloseFont(title_font);
        }
        if (body_font != NULL) {
            CloseFont(body_font);
        }
        if (small_font != NULL) {
            CloseFont(small_font);
        }
        if (bold_font != NULL) {
            CloseFont(bold_font);
        }
        return 1;

    default:
        return 0;
    }
}

int storygraph_ui_run(void)
{
    InkViewMain(main_handler);
    return 0;
}
