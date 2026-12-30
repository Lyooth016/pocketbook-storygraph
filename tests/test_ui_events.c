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
static int message_count;
static int open_menu_count;
static int open_keyboard_count;
static int hourglass_show_count;
static int hourglass_hide_count;
static int close_app_count;
static int close_font_count;
static int active_task = -1;
static int font_count;
static ifont fonts[4];
static imenu *last_menu;
static char keyboard_title[128];
static char last_message[512];
static iv_handler main_event_handler;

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
    (void)text;
    (void)flags;
}

ifont *OpenFont(const char *name, int size, int aa)
{
    (void)name;
    (void)size;
    (void)aa;
    if (font_count >= 4) {
        return NULL;
    }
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
    (void)handler;
    ++open_menu_count;
    last_menu = menu;
}

void OpenKeyboard(const char *title, char *buffer, int maxlen, int flags, iv_keyboardhandler handler)
{
    (void)buffer;
    (void)maxlen;
    (void)flags;
    (void)handler;
    ++open_keyboard_count;
    snprintf(keyboard_title, sizeof(keyboard_title), "%s", title);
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

static int tap_main_button(int index)
{
    UiRect rect = main_button_rect(index);
    return main_handler(EVT_POINTERUP, rect.x + rect.w / 2, rect.y + rect.h / 2);
}

static int run_test(void)
{
    int count;
    int updates;
    remove(CONFIGPATH "/pocketbook-storygraph/library.csv");
    mkdir(CONFIGPATH, 0775);
    mkdir(FLASHDIR, 0775);
    mkdir(FLASHDIR "/books", 0775);

    CHECK(main_handler(EVT_INIT, 0, 0) == 1);
    CHECK(active_task == 42);
    CHECK(panel_type == PANEL_DISABLED);
    CHECK(font_count == 4);
    CHECK(main_event_handler == NULL);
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
