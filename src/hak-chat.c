#include "wstring.h"

#include <locale.h>
#include <ncurses.h>
#include <wchar.h>
#include <wctype.h>

#define CTRL(ch) ((ch) & 0x1f)

typedef struct {
    int row;
    int col;
} DraftPos;

// MARK: draw the draft stuffs
static DraftPos walk_draft(const WString *draft, size_t cursor, int width,
                          int top, int first_row, int shown_rows)
{
    DraftPos pos = {0, 0};
    DraftPos caret = pos;
    const wchar_t *text = ws_cstr(draft);
    size_t length = ws_count(draft);

    for (size_t i = 0; i < length; i++) {
        wchar_t ch = text[i];
        int cells = ch == L'\n' ? 0 : wcwidth(ch);

        // the border has worked very hard to stay out of this draft
        if (pos.col + cells > width) {
            pos.row++;
            pos.col = 0;
        }
        if (i == cursor)
            caret = pos;
        if (ch == L'\n') {
            pos.row++;
            pos.col = 0;
            continue;
        }
        if (pos.row >= first_row && pos.row - first_row < shown_rows)
            mvaddnwstr(top + pos.row - first_row, 1 + pos.col, text + i, 1);
        pos.col += cells;
    }
    return cursor == length ? pos : caret;
}

static void draw_editor(const WString *draft, size_t cursor)
{
    int rows, cols;
    getmaxyx(stdscr, rows, cols);
    erase();
    if (rows < 6 || cols < 6) {
        refresh();
        return;
    }

    int top = rows - 6;
    int shown = 4;
    int width = cols - 4;
    DraftPos caret = walk_draft(draft, cursor, width, 0, 0, 0);
    int first = caret.row < shown ? 0 : caret.row - shown + 1;

    mvhline(top, 0, ACS_HLINE, cols);
    mvaddnstr(top, 2, " draft ", cols - 3); // replace with hak-chat or username or smthn
    mvhline(rows - 1, 0, ACS_HLINE, cols - 1);
    mvvline(top + 1, 0, ACS_VLINE, shown);
    mvvline(top + 1, cols - 1, ACS_VLINE, shown);
    if (!ws_count(draft))
        mvaddnstr(top + 1, 1, "Type something...", width); // also modular, replace with whatever u want
    else
        walk_draft(draft, cursor, width, top + 1, first, shown);
    move(top + 1 + caret.row - first, 1 + caret.col);
    refresh();
}

// MARK: keyboard stuffs
static void add_char(WString *draft, size_t *cursor, wchar_t ch)
{
    if (ws_insert(draft, *cursor, ch))
        (*cursor)++;
}

static void backspace(WString *draft, size_t *cursor)
{
    if (*cursor)
        ws_remove_at(draft, --(*cursor), NULL);
}

int main(void)
{
    setlocale(LC_ALL, "");
    WString *draft = ws_new();
    if (!draft)
        return 1;
    size_t cursor = 0;
    initscr();
    raw();
    noecho();
    keypad(stdscr, true);

    for (;;) {
        draw_editor(draft, cursor);
        wint_t key;
        int kind = get_wch(&key);
        if (kind == ERR)
            break;
        if (kind == KEY_CODE_YES) {
            switch (key) {
                case KEY_LEFT:
                    if (cursor)
                        cursor--;
                    break;
                case KEY_RIGHT:
                    if (cursor < ws_count(draft))
                        cursor++;
                    break;
                case KEY_HOME:
                    cursor = 0;
                    break;
                case KEY_END:
                    cursor = ws_count(draft);
                    break;
                case KEY_DC:
                    ws_remove_at(draft, cursor, NULL);
                    break;
                case KEY_BACKSPACE:
                    backspace(draft, &cursor);
                    break;
                case KEY_ENTER:
                    add_char(draft, &cursor, L'\n');
                    break;
                default:
                    break;
            }
        } else if (key == CTRL('Q') || key == CTRL('X') || key == CTRL('C')) {
            break;
        } else if (key == 127 || key == CTRL('H')) {
            backspace(draft, &cursor);
        } else if (key == L'\r' || key == L'\n') {
            add_char(draft, &cursor, L'\n');
        } else if (iswprint(key)) {
            add_char(draft, &cursor, (wchar_t)key);
        }
    }

    endwin();
    ws_free(draft);
    return 0;
}
