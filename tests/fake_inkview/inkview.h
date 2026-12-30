#ifndef POCKETBOOK_STORYGRAPH_FAKE_INKVIEW_H
#define POCKETBOOK_STORYGRAPH_FAKE_INKVIEW_H

typedef struct {
    int unused;
} ifont;

typedef struct imenu_s {
    short type;
    short index;
    char *text;
    struct imenu_s *submenu;
} imenu;

typedef int (*iv_handler)(int type, int par1, int par2);
typedef void (*iv_menuhandler)(int index);
typedef void (*iv_keyboardhandler)(char *text);

#define DEFAULTFONT "sans"
#define DEFAULTFONTB "sans-bold"
#define BLACK 0x000000
#define WHITE 0xffffff
#define DGRAY 0x555555
#define LGRAY 0xaaaaaa
#define ICON_INFORMATION 1
#define ICON_WARNING 3
#define ICON_ERROR 4
#define ALIGN_LEFT 1
#define ALIGN_CENTER 2
#define ALIGN_RIGHT 4
#define ALIGN_FIT 8
#define VALIGN_TOP 16
#define VALIGN_MIDDLE 32
#define ITEM_HEADER 1
#define ITEM_ACTIVE 2
#define KBD_NORMAL 0
#define KBD_NOSELECT 0x200
#define PANEL_DISABLED 0
#define EVT_INIT 21
#define EVT_EXIT 22
#define EVT_SHOW 23
#define EVT_KEYPRESS 25
#define EVT_POINTERUP 29
#define EVT_POINTERDOWN 30
#define EVT_POINTERMOVE 31
#define EVT_REPAINT 43
#define EVT_POINTERDRAG 44
#define EVT_POINTERCANCEL 45
#define IV_KEY_POWER 0x01
#define IV_KEY_OK 0x0a
#define IV_KEY_UP 0x11
#define IV_KEY_DOWN 0x12
#define IV_KEY_LEFT 0x13
#define IV_KEY_RIGHT 0x14
#define IV_KEY_MINUS 0x15
#define IV_KEY_PLUS 0x16
#define IV_KEY_MENU 0x17
#define IV_KEY_PREV 0x18
#define IV_KEY_NEXT 0x19
#define IV_KEY_HOME 0x1a
#define IV_KEY_BACK 0x1b
#define CONFIGPATH "/tmp/pocketbook-storygraph-ui-config"
#define FLASHDIR "/tmp/pocketbook-storygraph-ui-flash"

int ScreenWidth(void);
int ScreenHeight(void);
void ClearScreen(void);
void FullUpdate(void);
void PartialUpdate(int x, int y, int w, int h);
void FillArea(int x, int y, int w, int h, int color);
void DrawRect(int x, int y, int w, int h, int color);
void DrawLine(int x1, int y1, int x2, int y2, int color);
void SetFont(const ifont *font, int color);
void DrawTextRect(int x, int y, int w, int h, const char *text, int flags);
void SetClip(int x, int y, int w, int h);
int TextRectHeight(int width, const char *text, int flags);
ifont *OpenFont(const char *name, int size, int aa);
void CloseFont(ifont *font);
void Message(int icon, const char *title, const char *text, int timeout);
void OpenMenu(imenu *menu, int pos, int x, int y, iv_menuhandler handler);
void OpenKeyboard(const char *title, char *buffer, int maxlen, int flags, iv_keyboardhandler handler);
void ShowHourglassForce(void);
void HideHourglass(void);
void CloseApp(void);
void SetPanelType(int type);
int MultitaskingSupported(void);
int GetCurrentTask(void);
int SetActiveTask(int task, int subtask);
void InkViewMain(iv_handler handler);

#endif
