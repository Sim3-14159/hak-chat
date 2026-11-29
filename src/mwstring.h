#ifndef MWSTRING_H
#define MWSTRING_H

#include <stddef.h>
#include <wchar.h>

// one screen row uses text[start] through text[end - 1]. start == end means
// an empty row. the chars themselves are still in the draft where we left them.
typedef struct {
    size_t start;
    size_t end;
} MWRow;

/* Rows borrow indexes into text. Caller frees the returned array. */
MWRow *mws_wrap(const wchar_t *text, int width, size_t *count);
// both helpers count terminal columns.
int mws_char_width(wchar_t ch);
int mws_column(const wchar_t *text, size_t start, size_t end);

#endif
