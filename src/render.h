#include "hak_writer.h"
#include "room.h"
#include "wstring.h"

// Render a message into a WString & wrap it
WString *render_message(const HakMessage *msg, size_t width);

// 
bool append_wrapped(WString *output, const wchar_t *text, size_t width,
                    size_t *column);
