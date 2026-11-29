#ifndef HAK_ROOM_H
#define HAK_ROOM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include <sys/un.h>
#include <wchar.h>

// cap the decoded message at 1000 wide chars and allow up to 4 bytes per char
// on the socket for UTF-8. the extra +1 in buffers is for the ending zero.
#define HAK_TEXT 1000
#define HAK_BYTES (HAK_TEXT * 4)
#define HAK_NAME 64
// this is how many recent messages we keep in memory. all.chat can keep growing.
#define HAK_HISTORY 80
// the socket is the inbox. the log is what we can still read after hakd quits.
#define HAK_LOG "all.chat"
#define HAK_SOCKET "hakd.sock"

// one decoded log record. when is seconds since the Unix epoch.
typedef struct {
    intmax_t when;
    char user[HAK_NAME];
    wchar_t text[HAK_TEXT + 1];
} HakMessage;

// next points at the slot the next message will overwrite. when we hit the
// end of the array we loop back to zero. no shuffling 80 messages every time.
typedef struct {
    HakMessage items[HAK_HISTORY];
    size_t count;
    size_t next;
} HakHistory;

// used by both ends so they agree where the room is without hunting around /tmp.
const char *hak_default_room(void);
bool hak_address(const char *room, struct sockaddr_un *address);
void hak_username(uid_t uid, char name[HAK_NAME]);
// decode and check message contents. text is usable when this returns true.
bool hak_clean_message(const char *bytes, wchar_t text[HAK_TEXT + 1]);
bool hak_write_all(int fd, const char *bytes, size_t len);
// send one message and wait for hakd's reply. why gets a message on failure.
bool hak_send(const char *room, const wchar_t *text, const char **why);
bool hak_read_history(const char *path, HakHistory *history);
// i counts from the oldest message we kept. use i < history->count.
const HakMessage *hak_history_at(const HakHistory *history, size_t i);

#endif
