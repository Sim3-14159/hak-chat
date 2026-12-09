// TODO: this thing only sends rn. it doesn't watch all.chat yet so incoming
// msgs won't magically show up here (would be cool tho)

#include "hak_writer.h"
#include "mwstring.h"
#include "room.h"
#include "render.h"
#include "wstring.h"

#include <locale.h>
#include <ncurses.h> // #%&$ (haha get it its ncurses so i cursed funny right hahaha ok ill leave now)
#include <signal.h>
#include <stdlib.h>
#include <wchar.h>
#include <wctype.h>

//MARK: ctrl key stuffs
// ctrl-letter is the low 5 bits of the letter. this is how q becomes ctrl-q.
// we're in raw mode below so the terminal actually lets us have these keys.
#define CTRL(ch) ((ch) & 0x1f)

//MARK: draw the draft stuffs
// the cursor is an index in the draft. curses wants a row and column. naturally
// those are two different things, so first find which wrapped row owns the index.
static size_t cursor_row(const wchar_t *text, const MWRow *rows, size_t count, size_t cursor)
{
    // at a soft wrap, the end of one row is also the start of the next. pick the
    // next row there. at a real newline, stay at the end until we move past it.
    size_t row = 0;
    while (row + 1 < count && (cursor > rows[row].end ||
        (cursor == rows[row].end && text[cursor] != L'\n')))
        row++;
    return row;
}

//MARK: actually draw the draft box
// redraw the draft after each key. the draft stays put in memory even when the
// terminal gets resized and suddenly wants every word in a different spot.
static void draw_editor(const WString *draft, size_t cursor, const wchar_t *notice)
{
    int height, cols;
    getmaxyx(stdscr, height, cols);
    erase();
    if (height < 6 || cols < 6) {
        refresh();
        return;
    }

    const wchar_t *text = ws_cstr(draft);
    // leave a little room for the sides of the box and for the cursor after the last char.
    int width = cols - 4;
    size_t count;
    MWRow *rows = mws_wrap(text, width, &count);
    if (!rows) {
        refresh();
        return;
    }
    size_t row = cursor_row(text, rows, count, cursor);
    // let the box grow up from the bottom, but stop at a third of the terminal.
    // once it's full, slide the first visible row down so we can still see the cursor.
    size_t shown = (size_t)(height / 3);
    if (shown > count)
        shown = count;
    size_t first = row < shown ? 0 : row - shown + 1;
    int top = height - (int)shown - 2;

    // this line only shows feedback from sending. live chat goes above the draft later.
    if (*notice)
        mvaddnwstr(top - 1, 1, notice, width);
    mvhline(top, 0, ACS_HLINE, cols);
    mvaddnstr(top, 2, " draft ", cols - 3); // replace with hak-chat or username or smthn like that
    mvhline(height - 1, 0, ACS_HLINE, cols - 1);
    mvvline(top + 1, 0, ACS_VLINE, (int)shown);
    mvvline(top + 1, cols - 1, ACS_VLINE, (int)shown);
    // the placeholder only lives on screen. it doesn't get sent along with ur message lol.
    if (!*text) {
        mvaddnstr(top + 1, 1, "Type something...", width); // also modular, replace with whatever u want
    } else {
        for (size_t i = 0; i < shown; i++) {
            MWRow line = rows[first + i];
            // move to the row and draw only the chars in this slice of the draft.
            if (line.start != line.end)
                mvaddnwstr(top + 1 + (int)i, 1, text + line.start, (int)(line.end - line.start));
        }
    }
    // curses leaves its cursor wherever it finished drawing, so put it back where we're typing.
    move(top + 1 + (int)(row - first), 1 + mws_column(text, rows[row].start, cursor));
    free(rows);
    refresh();
}

//MARK: keyboard stuffs
static void add_char(WString *draft, size_t *cursor, wchar_t ch)
{
    // only move past the new char if the string actually managed to insert it.
    if (ws_insert(draft, *cursor, ch))
        (*cursor)++;
}

static void backspace(WString *draft, size_t *cursor)
{
    // backspace eats the char before the cursor. at index zero there is no char before it.
    if (*cursor)
        ws_remove_at(draft, --(*cursor), NULL);
}

//MARK: up and down on wrapped rows
// up/down move between screen rows, including rows made by wrapping. they
// reuse the same layout as drawing so they don't disagree about where lines are.
static void cursor_vertical(const WString *draft, size_t *cursor, int *wanted_column, int direction)
{
    const wchar_t *text = ws_cstr(draft);
    size_t count;
    MWRow *rows = mws_wrap(text, COLS - 4, &count);
    if (!rows)
        return;

    size_t row = cursor_row(text, rows, count, *cursor);
    // remember the column on the first up/down. a short row might force us left,
    // but the next long row can still take us back to the column we wanted.
    if (*wanted_column < 0)
        *wanted_column = mws_column(text, rows[row].start, *cursor);
    if ((direction < 0 && row > 0) || (direction > 0 && row + 1 < count)) {
        size_t target = direction < 0 ? row - 1 : row + 1;
        size_t pos = rows[target].start;
        int col = 0;
        // walk the target row in screen columns. some chars take more than one, bc of course.
        while (pos < rows[target].end && col + mws_char_width(text[pos]) <= *wanted_column)
            col += mws_char_width(text[pos++]);
        // a soft wrap has two opinions about where the same cursor index should go
        if (pos == rows[target].end && pos > rows[target].start &&
            target + 1 < count && text[pos] != L'\n')
            pos--;
        *cursor = pos;
    }
    free(rows);
}

//MARK: send the draft
// big enough for the send errors and the deeply important answer to life.
#define NOTICE_SIZE 120

static void send_draft(WString *draft, size_t *cursor, wchar_t notice[NOTICE_SIZE])
{
    const wchar_t *text = ws_cstr(draft);
    // let the writer figure out if this is normal text, a command, or literally nothing.
    hakWriterResult result = hak_writer_handle(text);
    if (result.kind == HAK_WRITER_EMPTY)
        return;
    if (result.kind == HAK_WRITER_ERROR) {
        swprintf(notice, NOTICE_SIZE, L"%ls", result.reply);
        return;
    }

    // normal text gets sent as-is. /42 supplies replacement text. the daemon gets
    // a message body either way, so it doesn't need its own slash-command opinions.
    const char *why;
    if (!hak_send(hak_default_room(), result.reply ? result.reply : text, &why)) {
        swprintf(notice, NOTICE_SIZE, L"%s", why);
        return; // socket died. the draft doesn't have to go with it.
    }
    // only wipe the draft after hakd says it saved the message.
    swprintf(notice, NOTICE_SIZE, L"%ls", result.reply ? result.reply : L"Sent :D"); // replace "Sent" with anything
    ws_clear(draft);
    // ws_add_all(draft, , );
    *cursor = 0;
}

//MARK: start the editor
int main(void)
{
    // use the user's locale for wide chars. if a socket disappears while writing,
    // let the send code show an error instead of letting SIGPIPE kill the editor.
    setlocale(LC_ALL, "");
    signal(SIGPIPE, SIG_IGN);
    // Temporary sample history for exercising the message renderer.
    static const HakHistory test_history = {
        .items = {
            { .when = 1, .user = "Testuser1", .text = L"Content1" },
            { .when = 2, .user = "testuser2", .text = L"This is a message! It's not being shown above the message box because I didn't have enough time to do that :(" }
        },
        .count = 2,
        .next = 2
    };
    WString *draft = ws_new();
    if (!draft)
        return 1;
    for (size_t i = 0; i < test_history.count; i++) {
        const HakMessage *message = hak_history_at(&test_history, i);
        WString *rendered = render_message(message, 80);
        if (!rendered ||
            (i > 0 && !ws_add(draft, L'\n')) ||
            !ws_add_all(draft, rendered->data, ws_count(rendered))) {
            ws_free(rendered);
            ws_free(draft);
            return 1;
        }
        ws_free(rendered);
    }
    size_t cursor = 0;
    int wanted_column = -1;
    wchar_t notice[NOTICE_SIZE] = {0};
    //MARK: give curses the keyboard
    // curses takes over the terminal here. noecho lets our redraw do the typing,
    // and keypad mode makes arrow escape sequences come back as key codes.
    initscr();
    raw();
    noecho();
    keypad(stdscr, true);

    //MARK: read keys and redraw
    for (;;) {
        draw_editor(draft, cursor, notice);
        wint_t key;
        // get_wch tells us if it got text or a special key. keep those separate:
        // a unicode character can have the same number as a curses key code. fun yay time to die
        int kind = get_wch(&key);
        if (kind == ERR)
            break;
        if (kind == KEY_CODE_YES && (key == KEY_UP || key == KEY_DOWN)) {
            cursor_vertical(draft, &cursor, &wanted_column, key == KEY_UP ? -1 : 1);
            continue;
        }
        // anything except back-to-back vertical moves starts a new column preference.
        wanted_column = -1;
        // time for the friggin tedious bit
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
                    send_draft(draft, &cursor, notice);
                    break;
                default:
                    break;
            }
        } else if (key == CTRL('Q') || key == CTRL('X') || key == CTRL('C')) {
            break;
        } else if (key == CTRL('E')) {
            // ctrl e inserts newline
            add_char(draft, &cursor, L'\n');
        } 
        else if (key == 127 || key == CTRL('H')) {
            backspace(draft, &cursor);
        } else if (key == L'\r' || key == L'\n') {
            // Regular Enter sends.
            send_draft(draft, &cursor, notice);
        } else if (iswprint(key)) {
            add_char(draft, &cursor, (wchar_t)key);
        }
    }

    //MARK: give the terminal back pls
    // give the terminal back before leaving so the shell can be a shell again.
    // remove this for "shits and giggles" as they say to make people mad
    endwin();
    ws_free(draft);
    return 0;
}
