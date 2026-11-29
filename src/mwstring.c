#include "mwstring.h"

#include <stdlib.h>
#include <wctype.h>

// MARK: turning one string into many little horizontal problems
int mws_char_width(wchar_t ch)
{
    // one entry in a wide string doesn't necessarily take up one terminal cell.
    int width = wcwidth(ch);
    return width < 0 ? 1 : width;
}

int mws_column(const wchar_t *text, size_t start, size_t end)
{
    // add up the cell widths from the row start to the cursor to get its screen column.
    int column = 0;
    for (size_t i = start; i < end; i++)
        column += mws_char_width(text[i]);
    return column;
}

// rows are pairs of indexes into the original text. resizing the window
// doesn't sneak any extra newlines into the message we actually send.
MWRow *mws_wrap(const wchar_t *text, int width, size_t *count)
{
    *count = 0;
    if (width < 1)
        return NULL;

    // one row per character is stupid but at least it's easy to count
    MWRow *rows = malloc((wcslen(text) + 1) * sizeof(*rows));
    if (!rows)
        return NULL;

    // scan forward until the draft ends, an explicit newline shows up, or we run out of columns.
    size_t start = 0;
    for (;;) {
        size_t end = start;
        size_t last_space = start;
        int column = 0;
        while (text[end] && text[end] != L'\n') {
            int next_width = mws_char_width(text[end]);
            if (column + next_width > width && end > start) {
                // back up to the last space if the word won't fit. with no space to back up to,
                // split the word here so we can keep going.
                if (last_space > start && !iswspace(text[end]))
                    end = last_space;
                break;
            }
            column += next_width;
            end++;
            // remember the spot after the space. that's where the next word starts.
            if (iswspace(text[end - 1]))
                last_space = end;
        }

        // end is exclusive. skip a real newline for the next row. at a soft wrap,
        // the next row starts right at end so we don't eat a character.
        rows[(*count)++] = (MWRow){start, end};
        if (!text[end])
            return rows;
        start = end + (text[end] == L'\n');
    }
}
