/**
 * Wide character String function definitions 
 */

#include <stdint.h>
#include <stdlib.h>

#include "wstring.h"

// MARK: string stuffs

#define INITIAL_SIZE 8
#define X(p)                                                                                       \
    if (!p)                                                                                        \
        return NULL;
#define MIN(x, y) (x > y ? y : x)

WString *ws_new(void)
{
    ws new = malloc(sizeof(WString));
    X(new);

    new->count = 0;
    new->data = malloc((sizeof(wchar_t) * (INITIAL_SIZE + 1)));
    new->capacity = INITIAL_SIZE;
    if (!new->data) {
        free(new->data);
        free(new);
        return NULL;
    }
    new->data[0] = L'\0';
    return new;
}

void ws_free(ws a)
{
    if (!a)
        return;
    free(a->data);
    free(a);
}

size_t ws_count(const WString *a)
{
    if (!a)
        return 0;
    return a->count;
}

const wchar_t *ws_cstr(const WString *a)
{
    return a ? a->data : L"";
}

bool ws_reserve(WString *a, size_t n)
{
    if (!a)
        return false;
    if (n <= a->capacity)
        return true;
    if (n > SIZE_MAX / sizeof(wchar_t) - 1)
        return false;
    wchar_t *newmem = malloc(sizeof(wchar_t) * (n + 1));
    if (!newmem)
        return false;

    for (size_t i = 0; i <= a->count; i++)
        newmem[i] = a->data[i];
    free(a->data);
    a->data = newmem;
    a->capacity = n;
    return true;
}

bool ws_add(WString *a, wchar_t value)
{
    if (!a)
        return false;

    if (a->count >= a->capacity)
        if (!ws_reserve(a, a->capacity * 2))
            return false;

    a->data[a->count] = value;
    a->data[++a->count] = L'\0';
    return true;
}

bool ws_insert(WString *a, size_t i, wchar_t value)
{
    if (!a || i > a->count)
        return false;

    if (a->count >= a->capacity)
        if (!ws_reserve(a, a->capacity * 2)) // double size
            return false;

    for (size_t j = a->count; j > i; j--) {
        a->data[j] = a->data[j - 1];
    }
    a->data[i] = value;
    a->data[++a->count] = L'\0';
    return true;
}

bool ws_get(const WString *a, size_t i, wchar_t *out)
{
    if (!a || !out || i >= a->count)
        return false;
    *out = a->data[i];
    return true;
}

bool ws_set(WString *a, size_t i, wchar_t value)
{
    if (!a)
        return false;
    if (i >= a->count) // || i < 0
        return false;
    a->data[i] = value;
    return true;
}

bool ws_copy_to(const WString *a, wchar_t *dest, size_t dest_len)
{
    if (!a || !dest || a->count > dest_len)
        return false;

    for (size_t i = 0; i < MIN(dest_len, a->count); i++)
        dest[i] = a->data[i];
    return true;
}

bool ws_index_of(const WString *a, wchar_t value, size_t *index)
{
    if (!a || !index)
        return false;

    for (size_t i = 0; i < a->count; i++) {
        if (a->data[i] == value) {
            *index = i;
            return true;
        }
    }
    return false;
}

bool ws_contains(const WString *a, wchar_t value)
{
    if (!a)
        return false;
    for (size_t i = 0; i < a->count; i++)
        if (a->data[i] == value)
            return true;
    return false;
}

bool ws_remove_at(WString *a, size_t i, wchar_t *out)
{
    if (!a || i >= a->count)
        return false;
    if (out)
        *out = a->data[i];

    for (size_t j = i; j < a->count - 1; j++) {
        a->data[j] = a->data[j + 1];
    }
    a->data[--a->count] = L'\0';
    return true;
}

bool ws_remove(WString *a, wchar_t value)
{
    if (!a)
        return false;
    for (size_t i = 0; i < a->count; i++) {
        if (a->data[i] == value) {
            for (size_t j = i; j < a->count - 1; j++)
                a->data[j] = a->data[j + 1];
            a->data[--a->count] = L'\0';
            return true;
        }
    }
    return false;
}

void ws_clear(WString *a)
{
    if (!a)
        return;
    a->count = 0;
    a->data[0] = L'\0';
}

/*** CUSTOM ONES (3 small) ****/

wchar_t ws_pop(ws a)
{
    if (!a)
        return 0;
    wchar_t value = 0;
    ws_remove_at(a, a->count - 1, &value);

    return value;
}

bool ws_reverse(ws a)
{
    if (!a || !a->data)
        return false;
    for (size_t i = 0; i < a->count / 2; i++) {
        wchar_t first = a->data[i];
        wchar_t second = a->data[a->count - i - 1];
        a->data[i] = second;
        a->data[a->count - i - 1] = first;
    }
    return true;
}

bool ws_add_all(ws a, wchar_t *values, size_t n)
{
    if (!a || !values || n > SIZE_MAX - a->count || !ws_reserve(a, a->count + n))
        return false;
    for (size_t i = 0; i < n; i++)
        ws_add(a, values[i]);
    return true;
}
