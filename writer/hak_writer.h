#ifndef HAK_WRITER_H
#define HAK_WRITER_H

#include <wchar.h>

// the caller ignores EMPTY, sends the draft for MESSAGE, sends the reply for
// COMMAND, and shows the reply locally for ERROR.
typedef enum {
    HAK_WRITER_EMPTY,
    HAK_WRITER_MESSAGE,
    HAK_WRITER_COMMAND,
    HAK_WRITER_ERROR
} hakWriterKind;

typedef struct {
    hakWriterKind kind;
    const wchar_t *reply; // fixed text, leave its memory alone :D
} hakWriterResult;

// MESSAGE means send the input. COMMAND means send the reply.
hakWriterResult hak_writer_handle(const wchar_t *line);

#endif
