#include "hak_writer.h"

#include <wctype.h>

// each entry wires a slash name to a function. the function gets the text
// after the name, so each command gets to decide what its own args mean.
typedef struct {
    const wchar_t *name;
    hakWriterResult (*run)(const wchar_t *args);
} Command;

// MARK: super duper secret thingy
static hakWriterResult answer_to_everything(const wchar_t *args)
{
    // whitespace after the name has already been skipped. anything left is an arg.
    if (*args)
        return (hakWriterResult){HAK_WRITER_ERROR, L"/42 takes no arguments."};
    return (hakWriterResult){HAK_WRITER_COMMAND,
        L"42: the answer to life, the universe, and everything."};
}
static hakWriterResult aint_slack_buddy(const wchar_t *args)
{
    // whitespace after the name has already been skipped. anything left is an arg.
    if (*args)
        return (hakWriterResult){HAK_WRITER_ERROR, L"/:sob: takes no arguments."};
    return (hakWriterResult){HAK_WRITER_COMMAND,
        L"dude stop trying to do emojis. we dont like emojis here. boooo"};
}

//MARK: COMMANDS YIPEE
// add commands here, otherwise we get an if statement for every thought we've ever had
static const Command commands[] = {
    {L"/42", answer_to_everything},
    {L"/:sob:", aint_slack_buddy},
};

hakWriterResult hak_writer_handle(const wchar_t *line)
{
    if (!line)
        return (hakWriterResult){HAK_WRITER_EMPTY, NULL};
    // only move our pointer for command detection. normal messages keep their
    // original whitespace when the caller sends them.
    while (iswspace(*line))
        line++;
    if (!*line)
        return (hakWriterResult){HAK_WRITER_EMPTY, NULL};
    if (*line != L'/')
        return (hakWriterResult){HAK_WRITER_MESSAGE, NULL};

    // find where the name ends, then skip the whitespace before the args.
    const wchar_t *args = line;
    while (*args && !iswspace(*args))
        args++;
    size_t name_len = (size_t)(args - line);
    while (iswspace(*args))
        args++;

    // compare the whole name before calling its function. /42 and /420 are
    // different names, shockingly. the caller deals with the socket or the UI.
    for (size_t i = 0; i < sizeof(commands) / sizeof(commands[0]); i++) {
        if (wcslen(commands[i].name) == name_len && wcsncmp(line, commands[i].name, name_len) == 0)
            return commands[i].run(args);
    }
    return (hakWriterResult){HAK_WRITER_ERROR, L"Unknown command."};
}
