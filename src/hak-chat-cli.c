#include "hak_writer.h"
#include "room.h"

#include <inttypes.h>
#include <locale.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// MARK: make sure messages work before asking curses to have opinions about them
int main(int argc, char **argv)
{
    setlocale(LC_ALL, "");
    signal(SIGPIPE, SIG_IGN);
    // same directory selection as the window and daemon, so terminal commands
    // land in the room we were actually trying to use.
    const char *room = hak_default_room();
    if (argc == 3 && !strcmp(argv[1], "--send")) {
        wchar_t text[HAK_TEXT + 1];
        // argv is bytes. turn it into the same wide text the editor gives the writer.
        if (!hak_clean_message(argv[2], text)) {
            fprintf(stderr, "Message is empty, too long, or contains invalid text.\n");
            return 1;
        }
        // use the same /42 handler as the window. an unknown command stays local.
        hakWriterResult result = hak_writer_handle(text);
        if (result.kind == HAK_WRITER_ERROR) {
            fprintf(stderr, "%ls\n", result.reply);
            return 1;
        }
        const char *why;
        if (hak_send(room, result.reply ? result.reply : text, &why))
            return 0;
        fprintf(stderr, "%s\n", why);
        return 1;
    }
    if (argc == 2 && !strcmp(argv[1], "--history")) {
        struct sockaddr_un check;
        // check the room path fits before putting it into another room-sized buffer.
        if (!hak_address(room, &check))
            return 1;
        char path[sizeof(check.sun_path)];
        snprintf(path, sizeof(path), "%s/%s", room, HAK_LOG);
        // this holds the last 80 messages in memory, so give it heap space.
        HakHistory *history = malloc(sizeof(*history));
        if (!history)
            return 1;
        int result = 0;
        if (!hak_read_history(path, history)) {
            fprintf(stderr, "Couldn't read history at %s\n", path);
            result = 1;
        } else {
            // walk oldest to newest. hak_history_at knows where the ring starts.
            for (size_t i = 0; i < history->count; i++) {
                const HakMessage *msg = hak_history_at(history, i);
                printf("[%jd] %s: %ls\n", msg->when, msg->user, msg->text);
            }
        }
        free(history);
        return result;
    }
    // if the args didn't match a mode, give the poor human something to work with.
    puts("Usage: hak-chat-cli --history | --send TEXT  (set HAK_CHAT_ROOM for a different room)");
    return 1;
}
