#include "room.h"

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#include <wctype.h>

//MARK: room address stuffs
const char *hak_default_room(void)
{
    static char fallback[64];
    // both clients and hakd do this. if nobody picked a room, getuid() gives us
    // the number to stick in /tmp/hak-chat-###. same account, same default folder.
    const char *env = getenv("HAK_CHAT_ROOM");
    if (env && *env)
        return env;
    snprintf(fallback, sizeof(fallback), "/tmp/hak-chat-%ju", (uintmax_t)getuid());
    return fallback;
}

//MARK: turn the room path into a socket address
bool hak_address(const char *room, struct sockaddr_un *address)
{
    // AF_UNIX means this address is a path on this machine. snprintf tells us
    // how long it would've been, so we can reject a path that got cut off.
    memset(address, 0, sizeof(*address));
    address->sun_family = AF_UNIX;
    int n = snprintf(address->sun_path, sizeof(address->sun_path), "%s/%s", room, HAK_SOCKET);
    return n >= 0 && (size_t)n < sizeof(address->sun_path);
}

//MARK: turn uid into a username
void hak_username(uid_t uid, char name[HAK_NAME])
{
    // look up the UID the kernel gave us. if there's no usable name, uid-###
    // still says who sent it without putting weird stuff into the log fields.
    struct passwd *account = getpwuid(uid);
    if (!account || strlen(account->pw_name) >= HAK_NAME ||
        strspn(account->pw_name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-$")
            != strlen(account->pw_name)) {
        snprintf(name, HAK_NAME, "uid-%ju", (uintmax_t)uid);
        return;
    }
    snprintf(name, HAK_NAME, "%s", account->pw_name);
}

//MARK: wire stuffs
bool hak_clean_message(const char *bytes, wchar_t text[HAK_TEXT + 1])
{
    mbstate_t state = {0};
    const char *start = bytes;
    // decode using the current locale. start becomes NULL if we reached the
    // ending zero. if it still points somewhere, the whole message didn't fit.
    size_t count = mbsrtowcs(text, &start, HAK_TEXT + 1, &state);
    if (count == (size_t)-1 || start || count == 0)
        return false;

    // let newlines through for multiline drafts. check for at least one actual
    // character besides whitespace, so enter enter enter isn't a message.
    bool something = false;
    for (size_t i = 0; i < count; i++) {
        if (text[i] == L'\n')
            continue;
        if (!iswprint(text[i]))
            return false; // no thanks, I like my terminal where I left it
        if (!iswspace(text[i]))
            something = true;
    }
    return something;
}

//MARK: write the whole thing pls
bool hak_write_all(int fd, const char *bytes, size_t len)
{
    // write can say 'yeah i wrote some of that' and return early. move the
    // pointer forward by what actually went out, and retry if a signal interrupted it.
    while (len) {
        ssize_t n = write(fd, bytes, len);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return false;
        bytes += n;
        len -= (size_t)n;
    }
    return true;
}

//MARK: send a msg and wait for hakd
bool hak_send(const char *room, const wchar_t *text, const char **why)
{
    char bytes[HAK_BYTES + 1];
    char reply = 0;
    mbstate_t state = {0};
    const wchar_t *start = text;
    // the editor has wide chars. convert them into bytes before using the socket.
    size_t size = wcsrtombs(bytes, &start, sizeof(bytes), &state);
    if (size == (size_t)-1 || start || size == 0) {
        *why = "Can't encode that message. Check your UTF-8 locale.";
        return false;
    }
    struct sockaddr_un address;
    if (!hak_address(room, &address)) {
        *why = "Room path is too long.";
        return false;
    }
    // a stream is just a run of bytes. each submission opens its own connection
    // and gets a single reply, so there's very little protocol to keep track of.
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
        *why = "Couldn't open a socket.";
        return false;
    }
    // give socket reads and writes a timeout so ctrl-s can't wait forever for a reply.
    struct timeval timeout = {2, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    *why = "Can't reach HakD. Is it running for this room?";
    bool ok = false;
    if (connect(fd, (struct sockaddr *)&address, sizeof(address)) == 0) {
        *why = "HakD didn't confirm delivery.";
        // SHUT_WR tells hakd we're done sending and lets it read EOF. keep the
        // other half open so we can hear back whether it actually saved anything.
        if (hak_write_all(fd, bytes, size) && shutdown(fd, SHUT_WR) == 0 &&
            read(fd, &reply, 1) == 1) {
            // + means saved, - means rejected, ! means the log write failed.
            ok = reply == '+';
            if (reply == '-')
                *why = "HakD rejected the message (empty, too long, or invalid text).";
            if (reply == '!')
                *why = "HakD couldn't save the message.";
        }
    }
    close(fd);
    return ok;
}

//MARK: history stuffs
// one log record per line. hex is ugly, but so is debugging escaped escapes at 2 am.
static bool read_record(char *line, HakMessage *msg)
{
    // the record has two tabs: time, username, then the message in hex.
    // split the fields in place because this is a scratch copy of the line anyway.
    char *user = strchr(line, '\t');
    if (!user)
        return false;
    *user++ = 0;
    char *end;
    errno = 0;
    intmax_t when = strtoimax(line, &end, 10);
    if (end == line || *end || errno)
        return false;

    char *hex = strchr(user, '\t');
    if (!hex)
        return false;
    *hex++ = 0;
    if (!*user || strlen(user) >= sizeof(msg->user) ||
        strspn(user, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-$") != strlen(user))
        return false;

    // there should be two hex digits per byte and a final newline. a half
    // written record at the end of the file is useless to us.
    size_t length = strlen(hex);
    if (length < 3 || hex[length - 1] != '\n' || (length - 1) % 2 ||
        (length - 1) / 2 > HAK_BYTES)
        return false;
    char bytes[HAK_BYTES + 1];
    const char *digits = "0123456789abcdef";
    size_t j = 0;
    // decode each pair. the first digit is the top four bits and the second
    // is the bottom four. then the normal message checker gets another go at it.
    for (size_t i = 0; i < length - 1; i += 2) {
        const char *high = strchr(digits, hex[i]);
        const char *low = strchr(digits, hex[i + 1]);
        if (!high || !low)
            return false;
        int value = (int)(high - digits) * 16 + (int)(low - digits);
        if (!value)
            return false;
        bytes[j++] = (char)value;
    }
    bytes[j] = 0;
    if (!hak_clean_message(bytes, msg->text))
        return false;
    msg->when = when;
    strcpy(msg->user, user);
    return true;
}

//MARK: read all.chat and keep the recent stuff
bool hak_read_history(const char *path, HakHistory *history)
{
    // history only needs to read. check we opened a regular file before passing
    // it to stdio, so a wrong path doesn't leave fgets waiting on a pipe.
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0)
        return false;
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        close(fd);
        return false;
    }
    FILE *file = fdopen(fd, "r");
    if (!file) {
        close(fd);
        return false;
    }
    history->count = 0;
    history->next = 0;
    // TODO: tail from an offset. yes, rereading the file is as fancy as it sounds.
    char line[2 * HAK_BYTES + HAK_NAME + 40];
    while (fgets(line, sizeof(line), file)) {
        // if the buffer filled before a newline, skip the rest of that record.
        // don't let the leftover half pretend to be a whole new message.
        if (!strchr(line, '\n')) {
            int ch;
            while ((ch = fgetc(file)) != EOF && ch != '\n')
                ;
            continue;
        }
        HakMessage msg = {0};
        if (read_record(line, &msg)) {
            // keep the newest records by overwriting the oldest slot once it's full.
            // the log on disk still has the earlier ones. we're only replacing memory.
            history->items[history->next] = msg;
            history->next = (history->next + 1) % HAK_HISTORY;
            if (history->count < HAK_HISTORY)
                history->count++;
        }
    }
    bool ok = !ferror(file);
    fclose(file);
    return ok;
}

//MARK: find a msg in the history ring
const HakMessage *hak_history_at(const HakHistory *history, size_t i)
{
    // back up count slots from the next write position to get the oldest entry.
    // then add i and wrap around the array if the answer went past the end.
    return &history->items[(history->next + HAK_HISTORY - history->count + i) % HAK_HISTORY];
}
