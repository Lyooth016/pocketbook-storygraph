#include "../src/ui.c"

#include <errno.h>
#include <unistd.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "Check failed at %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        return 1; \
    } \
} while (0)

static int panel_type = -1;
static int full_update_count;
static int partial_update_count;
static int partial_x;
static int partial_y;
static int partial_w;
static int partial_h;
static int message_count;
static int open_menu_count;
static int open_keyboard_count;
static int hourglass_show_count;
static int hourglass_hide_count;
static int close_app_count;
static int close_font_count;
static int active_task = -1;
static int font_count;
static int font_sizes[4];
static int themes_text_seen;
static int tags_text_seen;
static int decimal_text_seen;
static int fraction_text_seen;
static int review_line_ui_text_seen;
static int fake_text_height;
static int clip_x;
static int clip_y;
static int clip_w;
static int clip_h;
static ifont fonts[4];
static imenu *last_menu;
static char keyboard_title[128];
static char last_message[512];
static iv_handler main_event_handler;
static iv_keyboardhandler fake_keyboard_handler;
static iv_menuhandler fake_menu_handler;
static char *fake_keyboard_buffer;
static int fake_keyboard_maxlen;
static int fake_keyboard_flags;

int ScreenWidth(void)
{
    return 758;
}

int ScreenHeight(void)
{
    return 1024;
}

void ClearScreen(void)
{
}

void FullUpdate(void)
{
    ++full_update_count;
}

void PartialUpdate(int x, int y, int w, int h)
{
    ++partial_update_count;
    partial_x = x;
    partial_y = y;
    partial_w = w;
    partial_h = h;
}

void FillArea(int x, int y, int w, int h, int color)
{
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    (void)color;
}

void DrawRect(int x, int y, int w, int h, int color)
{
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    (void)color;
}

void DrawLine(int x1, int y1, int x2, int y2, int color)
{
    (void)x1;
    (void)y1;
    (void)x2;
    (void)y2;
    (void)color;
}

void SetFont(const ifont *font, int color)
{
    (void)font;
    (void)color;
}

void DrawTextRect(int x, int y, int w, int h, const char *text, int flags)
{
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    (void)flags;
    if (strncmp(text, "Themes/tropes:", 14) == 0) {
        themes_text_seen = 1;
    }
    if (strncmp(text, "Tags:", 5) == 0) {
        tags_text_seen = 1;
    }
    if (strcmp(text, "Decimal") == 0) {
        decimal_text_seen = 1;
    }
    if (strcmp(text, "Fraction") == 0) {
        fraction_text_seen = 1;
    }
    if (strcmp(text, "Edit line") == 0 || strcmp(text, "Add line") == 0 ||
        strcmp(text, "Delete line") == 0 || strncmp(text, "Lines ", 6) == 0) {
        review_line_ui_text_seen = 1;
    }
}

void SetClip(int x, int y, int w, int h)
{
    clip_x = x;
    clip_y = y;
    clip_w = w;
    clip_h = h;
}

int TextRectHeight(int width, const char *text, int flags)
{
    (void)width;
    (void)flags;
    if (fake_text_height > 0) {
        return fake_text_height;
    }
    return (int)strlen(text) + 1;
}

ifont *OpenFont(const char *name, int size, int aa)
{
    (void)name;
    (void)aa;
    if (font_count >= 4) {
        return NULL;
    }
    font_sizes[font_count] = size;
    return &fonts[font_count++];
}

void CloseFont(ifont *font)
{
    (void)font;
    ++close_font_count;
}

void Message(int icon, const char *title, const char *text, int timeout)
{
    (void)icon;
    (void)title;
    (void)timeout;
    ++message_count;
    snprintf(last_message, sizeof(last_message), "%s", text);
}

void OpenMenu(imenu *menu, int pos, int x, int y, iv_menuhandler handler)
{
    (void)pos;
    (void)x;
    (void)y;
    ++open_menu_count;
    last_menu = menu;
    fake_menu_handler = handler;
}

void OpenKeyboard(const char *title, char *buffer, int maxlen, int flags, iv_keyboardhandler handler)
{
    ++open_keyboard_count;
    snprintf(keyboard_title, sizeof(keyboard_title), "%s", title);
    fake_keyboard_buffer = buffer;
    fake_keyboard_maxlen = maxlen;
    fake_keyboard_flags = flags;
    fake_keyboard_handler = handler;
}

void ShowHourglassForce(void)
{
    ++hourglass_show_count;
}

void HideHourglass(void)
{
    ++hourglass_hide_count;
}

void CloseApp(void)
{
    ++close_app_count;
}

void SetPanelType(int type)
{
    panel_type = type;
}

int MultitaskingSupported(void)
{
    return 1;
}

int GetCurrentTask(void)
{
    return 42;
}

int SetActiveTask(int task, int subtask)
{
    (void)subtask;
    active_task = task;
    return 0;
}

void InkViewMain(iv_handler handler)
{
    main_event_handler = handler;
}

static int tap_rect(UiRect rect)
{
    int x = rect.x + rect.w / 2;
    int y = rect.y + rect.h / 2;
    if (main_handler(EVT_POINTERDOWN, x, y) != 1) {
        return 0;
    }
    return main_handler(EVT_POINTERUP, x, y);
}

static int tap_main_button(int index)
{
    return tap_rect(main_button_rect(index));
}

static int tap_scroll_button(int index)
{
    return tap_rect(scroll_button_rect(index));
}

static int tap_detail_button(int index)
{
    return tap_rect(detail_button_rect(index));
}

static int tap_review_button(int index)
{
    return tap_rect(review_button_rect(index));
}

static int complete_menu(int index)
{
    iv_menuhandler handler = fake_menu_handler;
    if (handler == NULL) {
        return -1;
    }
    fake_menu_handler = NULL;
    handler(index);
    return 0;
}

static int complete_keyboard(const char *text)
{
    iv_keyboardhandler handler = fake_keyboard_handler;
    size_t length;
    if (handler == NULL) {
        return -1;
    }
    fake_keyboard_handler = NULL;
    if (text == NULL) {
        handler(NULL);
        return 0;
    }
    length = strlen(text);
    if (length > (size_t)fake_keyboard_maxlen) {
        return -1;
    }
    memcpy(fake_keyboard_buffer, text, length + 1);
    handler(fake_keyboard_buffer);
    return 0;
}

static void add_test_book(int index)
{
    Book book;
    char title[64];
    char date[11];
    snprintf(title, sizeof(title), "Book %02d", index);
    book_current_date(date);
    book_init(&book);
    if (book_set(&book, BOOK_TITLE, title) != 0 ||
        book_set(&book, BOOK_AUTHORS, "Test Author") != 0 ||
        book_set(&book, BOOK_READ_STATUS, "currently-reading") != 0 ||
        book_set(&book, BOOK_DATE_ADDED, date) != 0 ||
        book_set(&book, BOOK_STAR_RATING, "0") != 0 ||
        book_set(&book, BOOK_READ_COUNT, "0") != 0 ||
        book_set(&book, BOOK_LOCAL_PROGRESS, "0") != 0 ||
        book_set(&book, BOOK_LOCAL_MODIFIED, "1") != 0 ||
        library_add(&library, &book) != 0) {
        fprintf(stderr, "Could not add test book\n");
        exit(2);
    }
    book_free(&book);
}

static int prepare_sync_rows(void)
{
    size_t index;
    const size_t count = 20;
    pocketbook_library.books = calloc(count, sizeof(*pocketbook_library.books));
    sync_plan.added = calloc(count, sizeof(*sync_plan.added));
    if (pocketbook_library.books == NULL || sync_plan.added == NULL) {
        clear_sync();
        return -1;
    }
    pocketbook_library.count = count;
    pocketbook_library.capacity = count;
    sync_plan.added_count = count;
    sync_plan.pb_count = count;
    sync_plan.local_count = library.count;
    for (index = 0; index < count; ++index) {
        PocketBookBook *book = &pocketbook_library.books[index];
        book->title = malloc(32);
        book->path = malloc(32);
        if (book->title == NULL || book->path == NULL) {
            clear_sync();
            return -1;
        }
        snprintf(book->title, 32, "Sync book %02lu", (unsigned long)index);
        snprintf(book->path, 32, "/tmp/book-%02lu.epub", (unsigned long)index);
        book->current_page = 1;
        book->page_count = 100;
        sync_plan.added[index] = index;
    }
    return 0;
}

static int check_library_scroll_buttons(void)
{
    UiRect up = scroll_button_rect(0);
    UiRect down = scroll_button_rect(1);
    UiRect main = main_button_rect(0);
    CHECK(up.y == down.y);
    CHECK(up.x < down.x);
    CHECK(up.y + up.h <= main.y);
    CHECK(ScreenHeight() - UI_LIBRARY_TOOLBAR_HEIGHT <= up.y);
    CHECK(visible_rows() >= 1);
    return 0;
}

static int check_detail_layout(void)
{
    UiRect progress = detail_button_rect(0);
    UiRect status = detail_button_rect(2);
    UiRect rating = detail_button_rect(3);
    UiRect back = detail_button_rect(6);
    UiRect divider = detail_divider_rect(0);
    CHECK(progress.y == detail_button_rect(1).y);
    CHECK(status.y == detail_button_rect(5).y);
    CHECK(rating.y == detail_button_rect(4).y);
    CHECK(progress.y < status.y);
    CHECK(status.y < rating.y);
    CHECK(rating.y < back.y);
    CHECK(divider.y + divider.h <= progress.y);
    CHECK(detail_divider_rect(1).y == detail_divider_rect(2).y);
    CHECK(detail_divider_rect(1).x < detail_divider_rect(2).x);
    divider = detail_divider_rect(3);
    CHECK(divider.y + divider.h <= rating.y);
    CHECK(detail_review_rect().y + detail_review_rect().h <= detail_divider_rect(0).y);
    return 0;
}

static int check_review_layout(void)
{
    UiRect box = review_box_rect();
    UiRect edit = review_button_rect(0);
    UiRect clear = review_button_rect(1);
    UiRect save = review_button_rect(2);
    UiRect cancel = review_button_rect(3);
    CHECK(UI_REVIEW_BUTTON_COUNT == 4);
    CHECK(box.y + box.h <= edit.y);
    CHECK(edit.y == clear.y);
    CHECK(save.y == cancel.y);
    CHECK(edit.y < save.y);
    CHECK(edit.x + edit.w <= clear.x);
    CHECK(save.x + save.w <= cancel.x);
    return 0;
}

static int run_test(void)
{
    int count;
    int updates;
    int keyboards;
    int index;
    char error[256];
    Library loaded;
    remove(CONFIGPATH "/pocketbook-storygraph/library.csv");
    mkdir(CONFIGPATH, 0775);
    mkdir(FLASHDIR, 0775);
    mkdir(FLASHDIR "/books", 0775);

    CHECK(main_handler(EVT_INIT, 0, 0) == 1);
    CHECK(active_task == 42);
    CHECK(panel_type == PANEL_DISABLED);
    CHECK(font_count == 4);
    CHECK(font_sizes[0] == 42);
    CHECK(font_sizes[1] == 30);
    CHECK(font_sizes[2] == 23);
    CHECK(font_sizes[3] == 28);
    CHECK(main_event_handler == NULL);
    for (index = 0; index < 20; ++index) {
        add_test_book(index);
    }
    updates = full_update_count;
    CHECK(main_handler(EVT_SHOW, 0, 0) == 1);
    CHECK(full_update_count > updates);
    CHECK(main_handler(EVT_POINTERDOWN, 20, 20) == 1);
    CHECK(main_handler(EVT_POINTERCANCEL, 20, 20) == 1);

    count = message_count;
    CHECK(tap_main_button(0) == 1);
    CHECK(message_count == count + 1);
    CHECK(hourglass_show_count == hourglass_hide_count);
    CHECK(last_message[0] != '\0');

    count = open_keyboard_count;
    CHECK(tap_main_button(1) == 1);
    CHECK(open_keyboard_count == count + 1);
    CHECK(strstr(keyboard_title, "Search") != NULL);

    count = open_menu_count;
    CHECK(tap_main_button(2) == 1);
    CHECK(open_menu_count == count + 1);
    CHECK(last_menu == sort_menu);

    count = open_menu_count;
    CHECK(tap_main_button(3) == 1);
    CHECK(open_menu_count == count + 1);
    CHECK(last_menu == directory_menu);
    CHECK(picker_mode == PICK_IMPORT);
    CHECK(strcmp(directory_menu[1].text, "Use this folder") == 0);
    count = open_menu_count;
    directory_menu_selected(2);
    CHECK(open_menu_count == count + 1);
    CHECK(strcmp(picker_directory, FLASHDIR "/books") == 0);
    directory_menu_selected(1);
    CHECK(strcmp(picker_directory, FLASHDIR) == 0);

    count = open_menu_count;
    CHECK(tap_main_button(4) == 1);
    CHECK(open_menu_count == count + 1);
    CHECK(last_menu == directory_menu);
    CHECK(picker_mode == PICK_EXPORT);

    count = open_keyboard_count;
    CHECK(tap_main_button(5) == 1);
    CHECK(open_keyboard_count == count + 1);
    CHECK(strcmp(keyboard_title, "Book title") == 0);

    CHECK(view.count == 20);
    CHECK(top_book == 0);
    updates = full_update_count;
    count = partial_update_count;
    CHECK(main_handler(EVT_POINTERDOWN, 400, 800) == 1);
    CHECK(main_handler(EVT_POINTERMOVE, 400, 800 - 2 * UI_ROW_HEIGHT) == 1);
    CHECK(pointer_dragged == 1);
    CHECK(top_book == 2);
    CHECK(full_update_count == updates);
    CHECK(partial_update_count == count);
    CHECK(main_handler(EVT_REPAINT, 0, 0) == 1);
    CHECK(full_update_count == updates);
    CHECK(partial_update_count == count);
    CHECK(main_handler(EVT_POINTERUP, 400, 800 - 2 * UI_ROW_HEIGHT) == 1);
    CHECK(screen == SCREEN_LIBRARY);
    CHECK(full_update_count == updates);
    CHECK(partial_update_count == count + 1);
    CHECK(partial_x == 0);
    CHECK(partial_y == UI_TITLE_HEIGHT);
    CHECK(partial_w == ScreenWidth());
    CHECK(partial_h == ScreenHeight() - UI_TITLE_HEIGHT - UI_LIBRARY_TOOLBAR_HEIGHT);
    CHECK(main_handler(EVT_POINTERDOWN, 400, 400) == 1);
    CHECK(main_handler(EVT_POINTERDRAG, 400, 400 + UI_ROW_HEIGHT) == 1);
    CHECK(top_book == 1);
    CHECK(main_handler(EVT_POINTERUP, 400, 400 + UI_ROW_HEIGHT) == 1);
    CHECK(screen == SCREEN_LIBRARY);
    updates = full_update_count;
    count = partial_update_count;
    move_selection(1);
    CHECK(full_update_count == updates);
    CHECK(partial_update_count == count + 1);
    top_book = 0;
    selected_book = view.indices[0];
    draw_library();
    CHECK(check_library_scroll_buttons() == 0);
    updates = full_update_count;
    count = partial_update_count;
    CHECK(tap_scroll_button(1) == 1);
    CHECK(selected_book == view.indices[1]);
    CHECK(full_update_count == updates);
    CHECK(partial_update_count == count + 1);
    CHECK(tap_scroll_button(0) == 1);
    CHECK(selected_book == view.indices[0]);
    CHECK(full_update_count == updates);
    CHECK(partial_update_count == count + 2);
    CHECK(prepare_sync_rows() == 0);
    sync_active = 1;
    sync_top = 0;
    sync_selected = 0;
    screen = SCREEN_SYNC;
    draw_sync();
    CHECK(main_handler(EVT_POINTERDOWN, 400, 800) == 1);
    CHECK(main_handler(EVT_POINTERMOVE, 400, 800 - 2 * UI_SYNC_ROW_HEIGHT) == 1);
    CHECK(sync_top == 2);
    CHECK(main_handler(EVT_POINTERUP, 400, 800 - 2 * UI_SYNC_ROW_HEIGHT) == 1);
    CHECK(screen == SCREEN_SYNC);
    CHECK(sync_active == 1);
    clear_sync();
    screen = SCREEN_LIBRARY;
    top_book = 0;
    selected_book = view.indices[0];
    screen = SCREEN_DETAIL;
    themes_text_seen = 0;
    tags_text_seen = 0;
    decimal_text_seen = 0;
    fraction_text_seen = 0;
    draw_detail();
    CHECK(themes_text_seen == 0);
    CHECK(tags_text_seen == 0);
    CHECK(detail_review_rect().y == 392);
    CHECK(decimal_text_seen == 1);
    CHECK(fraction_text_seen == 0);
    CHECK(check_detail_layout() == 0);
    CHECK(book_set(&library.books[selected_book], BOOK_STAR_RATING, "0") == 0);
    count = open_menu_count;
    CHECK(tap_detail_button(3) == 1);
    CHECK(open_menu_count == count + 1);
    CHECK(last_menu == rating_menu);
    CHECK(rating_menu_mode == RATING_WHOLE);
    CHECK(strcmp(rating_menu[1].text, "1") == 0);
    CHECK(complete_menu(4) == 0);
    CHECK(strcmp(book_get(&library.books[selected_book], BOOK_STAR_RATING), "4") == 0);
    CHECK(tap_detail_button(4) == 1);
    CHECK(last_menu == rating_menu);
    CHECK(rating_menu_mode == RATING_FRACTION);
    CHECK(strcmp(rating_menu[1].text, ".25") == 0);
    CHECK(complete_menu(2) == 0);
    CHECK(strcmp(book_get(&library.books[selected_book], BOOK_STAR_RATING), "4.5") == 0);
    CHECK(tap_detail_button(4) == 1);
    CHECK(complete_menu(1) == 0);
    CHECK(strcmp(book_get(&library.books[selected_book], BOOK_STAR_RATING), "4.25") == 0);
    CHECK(tap_detail_button(3) == 1);
    CHECK(complete_menu(5) == 0);
    CHECK(strcmp(book_get(&library.books[selected_book], BOOK_STAR_RATING), "5") == 0);
    CHECK(tap_detail_button(4) == 1);
    CHECK(complete_menu(1) == 0);
    CHECK(strcmp(book_get(&library.books[selected_book], BOOK_STAR_RATING), "5") == 0);
    CHECK(tap_detail_button(3) == 1);
    CHECK(complete_menu(0) == 0);
    CHECK(strcmp(book_get(&library.books[selected_book], BOOK_STAR_RATING), "0") == 0);
    CHECK(tap_detail_button(4) == 1);
    CHECK(complete_menu(3) == 0);
    CHECK(strcmp(book_get(&library.books[selected_book], BOOK_STAR_RATING), "0.75") == 0);
    CHECK(tap_detail_button(3) == 1);
    CHECK(complete_menu(0) == 0);
    CHECK(strcmp(book_get(&library.books[selected_book], BOOK_STAR_RATING), "0.75") == 0);
    CHECK(tap_detail_button(4) == 1);
    CHECK(complete_menu(0) == 0);
    CHECK(strcmp(book_get(&library.books[selected_book], BOOK_STAR_RATING), "0") == 0);

    review_line_ui_text_seen = 0;
    CHECK(tap_detail_button(5) == 1);
    CHECK(screen == SCREEN_REVIEW);
    CHECK(review_line_count == 0);
    CHECK(check_review_layout() == 0);
    CHECK(review_line_ui_text_seen == 0);
    count = open_keyboard_count;
    CHECK(tap_review_button(0) == 1);
    CHECK(open_keyboard_count == count + 1);
    CHECK(strcmp(keyboard_title, "Edit review") == 0);
    CHECK(fake_keyboard_maxlen == UI_REVIEW_LINE_MAX);
    CHECK(fake_keyboard_flags == KBD_NORMAL);
    CHECK(fake_keyboard_buffer[0] == '\0');
    CHECK(complete_keyboard("First line") == 0);
    CHECK(review_line_count == 1);
    CHECK(review_sequential_edit == 1);
    CHECK(fake_keyboard_handler != NULL);
    CHECK(open_keyboard_count == count + 2);
    CHECK(complete_keyboard("Second line") == 0);
    CHECK(review_line_count == 2);
    CHECK(fake_keyboard_handler != NULL);
    CHECK(complete_keyboard(NULL) == 0);
    CHECK(fake_keyboard_handler == NULL);
    CHECK(review_sequential_edit == 0);

    CHECK(tap_review_button(0) == 1);
    CHECK(strcmp(fake_keyboard_buffer, "First line") == 0);
    CHECK(complete_keyboard("First edited") == 0);
    CHECK(strcmp(review_lines[0], "First edited") == 0);
    CHECK(strcmp(review_lines[1], "Second line") == 0);
    CHECK(fake_keyboard_handler != NULL);
    CHECK(strcmp(fake_keyboard_buffer, "Second line") == 0);
    CHECK(complete_keyboard(NULL) == 0);
    CHECK(strcmp(review_lines[0], "First edited") == 0);
    CHECK(strcmp(review_lines[1], "Second line") == 0);

    CHECK(tap_review_button(0) == 1);
    CHECK(complete_keyboard("First edited") == 0);
    CHECK(complete_keyboard("Second line") == 0);
    CHECK(review_line_count == 2);
    CHECK(complete_keyboard("") == 0);
    CHECK(review_line_count == 3);
    CHECK(fake_keyboard_handler != NULL);
    CHECK(complete_keyboard(NULL) == 0);
    CHECK(tap_review_button(2) == 1);
    CHECK(screen == SCREEN_DETAIL);
    CHECK(strcmp(book_get(&library.books[selected_book], BOOK_REVIEW),
                 "First edited\nSecond line\n") == 0);
    CHECK(book_is_modified(&library.books[selected_book]));
    library_init(&loaded);
    CHECK(storage_load(storage_path, &loaded, error, sizeof(error)) == 0);
    CHECK(loaded.count == library.count);
    CHECK(strcmp(book_get(&loaded.books[selected_book], BOOK_REVIEW),
                 "First edited\nSecond line\n") == 0);
    library_free(&loaded);

    CHECK(tap_detail_button(5) == 1);
    CHECK(tap_review_button(0) == 1);
    CHECK(complete_keyboard("Discard this line") == 0);
    CHECK(strcmp(review_lines[0], "Discard this line") == 0);
    CHECK(complete_keyboard(NULL) == 0);
    CHECK(tap_review_button(3) == 1);
    CHECK(screen == SCREEN_DETAIL);
    CHECK(strcmp(book_get(&library.books[selected_book], BOOK_REVIEW),
                 "First edited\nSecond line\n") == 0);

    CHECK(tap_detail_button(5) == 1);
    CHECK(tap_review_button(1) == 1);
    CHECK(review_line_count == 0);
    CHECK(tap_review_button(3) == 1);
    CHECK(screen == SCREEN_DETAIL);
    CHECK(strcmp(book_get(&library.books[selected_book], BOOK_REVIEW),
                 "First edited\nSecond line\n") == 0);

    CHECK(tap_detail_button(5) == 1);
    for (index = 0; index < 12; ++index) {
        char line[32];
        snprintf(line, sizeof(line), "Extra %02d", index);
        CHECK(review_append_line(line) == 0);
    }
    {
        UiRect box = review_box_rect();
        int start_y = box.y + box.h - 100;
        int end_y = start_y - 200;
        int x = box.x + box.w / 2;
        int previous_scroll;
        fake_text_height = 2000;
        review_scroll = 0;
        review_line_ui_text_seen = 0;
        draw_review();
        CHECK(review_text_height == 2000);
        CHECK(review_max_scroll() >= 200);
        CHECK(review_line_ui_text_seen == 0);
        CHECK(clip_x == 0);
        CHECK(clip_y == 0);
        CHECK(clip_w == ScreenWidth());
        CHECK(clip_h == ScreenHeight());
        updates = full_update_count;
        count = partial_update_count;
        keyboards = open_keyboard_count;
        CHECK(main_handler(EVT_POINTERDOWN, x, start_y) == 1);
        CHECK(main_handler(EVT_POINTERMOVE, x, end_y) == 1);
        CHECK(pointer_dragged == 1);
        CHECK(review_scroll == 200);
        CHECK(full_update_count == updates);
        CHECK(partial_update_count == count);
        CHECK(main_handler(EVT_REPAINT, 0, 0) == 1);
        CHECK(full_update_count == updates);
        CHECK(partial_update_count == count);
        CHECK(main_handler(EVT_POINTERUP, x, end_y) == 1);
        CHECK(open_keyboard_count == keyboards);
        CHECK(screen == SCREEN_REVIEW);
        CHECK(full_update_count == updates);
        CHECK(partial_update_count == count + 1);
        CHECK(partial_x == box.x);
        CHECK(partial_y == box.y);
        CHECK(partial_w == box.w);
        CHECK(partial_h == box.h);
        count = partial_update_count;
        CHECK(main_handler(EVT_KEYPRESS, IV_KEY_DOWN, 0) == 1);
        CHECK(review_scroll > 200);
        CHECK(full_update_count == updates);
        CHECK(partial_update_count == count + 1);
        previous_scroll = review_scroll;
        count = partial_update_count;
        CHECK(main_handler(EVT_POINTERDOWN, x, end_y) == 1);
        CHECK(main_handler(EVT_POINTERMOVE, x, start_y) == 1);
        CHECK(review_scroll == previous_scroll - 200);
        CHECK(full_update_count == updates);
        CHECK(partial_update_count == count);
        CHECK(main_handler(EVT_POINTERUP, x, start_y) == 1);
        CHECK(full_update_count == updates);
        CHECK(partial_update_count == count + 1);
        CHECK(partial_x == box.x);
        CHECK(partial_y == box.y);
        CHECK(partial_w == box.w);
        CHECK(partial_h == box.h);
    }
    fake_text_height = 0;
    review_scroll = 0;
    draw_review();
    keyboards = open_keyboard_count;
    CHECK(tap_review_button(0) == 1);
    CHECK(complete_keyboard(NULL) == 0);
    CHECK(open_keyboard_count == keyboards + 1);
    CHECK(strcmp(review_lines[0], "First edited") == 0);
    CHECK(tap_review_button(3) == 1);
    CHECK(strcmp(book_get(&library.books[selected_book], BOOK_REVIEW),
                 "First edited\nSecond line\n") == 0);

    {
        char long_line[UI_REVIEW_LINE_MAX + 2];
        memset(long_line, 'a', sizeof(long_line) - 1);
        long_line[sizeof(long_line) - 1] = '\0';
        review_editor_free();
        CHECK(review_editor_load(long_line) == 0);
        screen = SCREEN_REVIEW;
        count = open_keyboard_count;
        updates = message_count;
        start_review_edit();
        CHECK(open_keyboard_count == count);
        CHECK(message_count == updates + 1);
        CHECK(review_sequential_edit == 0);
        CHECK(strlen(review_lines[0]) == UI_REVIEW_LINE_MAX + 1);
        cancel_review();
    }

    CHECK(tap_detail_button(5) == 1);
    CHECK(review_line_count == 3);
    CHECK(tap_review_button(1) == 1);
    CHECK(review_line_count == 0);
    CHECK(tap_review_button(2) == 1);
    CHECK(screen == SCREEN_DETAIL);
    CHECK(book_get(&library.books[selected_book], BOOK_REVIEW)[0] == '\0');
    screen = SCREEN_LIBRARY;
    selected_book = 0;
    top_book = 0;
    draw_library();

    CHECK(main_handler(999, 0, 0) == 0);
    count = close_app_count;
    CHECK(main_handler(EVT_KEYPRESS, IV_KEY_POWER, 0) == 0);
    CHECK(close_app_count == count);
    CHECK(main_handler(EVT_KEYPRESS, IV_KEY_BACK, 0) == 1);
    CHECK(close_app_count == count + 1);
    updates = full_update_count;
    CHECK(main_handler(EVT_REPAINT, 0, 0) == 1);
    CHECK(full_update_count > updates);
    CHECK(main_handler(EVT_EXIT, 0, 0) == 1);
    CHECK(close_font_count == 4);

    remove(CONFIGPATH "/pocketbook-storygraph/library.csv");
    rmdir(CONFIGPATH "/pocketbook-storygraph");
    rmdir(CONFIGPATH);
    rmdir(FLASHDIR "/books");
    rmdir(FLASHDIR);
    return 0;
}

int main(void)
{
    if (run_test() != 0) {
        return 1;
    }
    puts("All UI event tests passed");
    return 0;
}
