#include "render.h"

#include <stdlib.h>
#include <wchar.h>

bool append_wrapped(WString *output, const wchar_t *text, size_t width,
                    size_t *column)
{
    for (size_t i = 0; text[i] != L'\0'; i++) {
        wchar_t ch = text[i];
        if (ch == L'\n') {
            if (!ws_add(output, ch))
                return false;
            *column = 0;
            continue;
        }

        // Shows how many characters are on the screen; usually 1
        int cells = wcwidth(ch);
        if (cells < 0)
            // being weird for some reason...
            cells = 1;
        if (width > 0 && *column > 0 && *column < width &&
            (size_t)cells > width - *column) {
            if (!ws_add(output, L'\n'))
                return false;
            *column = 0;
        } else if (width > 0 && *column >= width) {
            if (!ws_add(output, L'\n'))
                return false;
            *column = 0;
        }
        if (!ws_add(output, ch))
            return false;
        *column += (size_t)cells;
    }
    return true;
}

WString *render_message(const HakMessage *msg, size_t width)
{
    if (!msg)
        return NULL;

    wchar_t user[HAK_NAME + 1];
    size_t user_length = mbstowcs(user, msg->user, HAK_NAME);
    if (user_length == (size_t)-1)
        return NULL;
    user[user_length] = L'\0';

    WString *rendered = ws_new();
    if (!rendered)
        return NULL;

    size_t column = 0;
    if (!append_wrapped(rendered, L"┌", width, &column) ||
        !append_wrapped(rendered, user, width, &column) ||
        !append_wrapped(rendered, L"──(Fake Time)────────────────────\n│ ", width, &column) ||
        !append_wrapped(rendered, msg->text, width, &column)) {
        ws_free(rendered);
        return NULL;
    }
    return rendered;
}
