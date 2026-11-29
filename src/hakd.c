#include "room.h"
#include <errno.h>
#include <inttypes.h>
#include <locale.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>

//MARK: shutdown flag stuffs
// signal handlers only flip this flag. the main loop can do the actual
// cleanup without calling a bunch of stuff from inside a signal.
static volatile sig_atomic_t running = 1;

static void stop_running(int sig)
{
    (void)sig;
    running = 0;
}

//MARK: who even are you
// ask the kernel who connected. linux and macOS do this differently, because
// of course they do. this means the client never gets to write its own username.
static bool peer_uid(int fd, uid_t *uid)
{
#if defined(__linux__)
    struct ucred peer;
    socklen_t size = sizeof(peer);
    if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &peer, &size) != 0)
        return false;
    *uid = peer.uid;
    return true;
#else
    gid_t gid;
    return getpeereid(fd, uid, &gid) == 0;
#endif
}

//MARK: read one msg
// use a clock that only moves forward for timeouts. changing the date on your
// computer while sending a message shouldn't get a vote here.
static intmax_t ms_now(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0)
        return -1;
    return (intmax_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static bool read_message(int fd, char bytes[HAK_BYTES + 1])
{
    size_t used = 0;
    intmax_t start = ms_now();
    if (start < 0)
        return false;
    // give the whole submission 1.2 seconds. a client that sends one byte at
    // a time doesn't get a fresh timeout every time it bothers to do anything.
    while (used <= HAK_BYTES && running) {
        intmax_t now = ms_now();
        if (now < start || now - start >= 1200)
            return false;
        struct pollfd input = {fd, POLLIN, 0};
        if (poll(&input, 1, (int)(1200 - (now - start))) <= 0)
            return false;
        // read might give us only part of the message. leave space for one more
        // byte so a message exactly at the limit can still finish with EOF.
        ssize_t n = read(fd, bytes + used, HAK_BYTES + 1 - used);
        if (n < 0)
            return false;
        // EOF is the end of this submission. a zero byte inside the message would
        // make the string functions stop early, so reject that before adding our own.
        if (n == 0) {
            if (!used || memchr(bytes, '\0', used))
                return false;
            bytes[used] = 0;
            return true;
        }
        used += (size_t)n;
    }
    return false; // good try, your novel does not fit in the chat box
}

//MARK: the room's very glamorous database (a file)
static char save_message(int log, int fd)
{
    uid_t uid;
    char bytes[HAK_BYTES + 1];
    wchar_t clean[HAK_TEXT + 1];
    // first get the sender, then collect the bytes, then check they're real text.
    // fail here and nothing from this connection goes into all.chat.
    if (!peer_uid(fd, &uid) || !read_message(fd, bytes) || !hak_clean_message(bytes, clean))
        return '-';

    char user[HAK_NAME];
    hak_username(uid, user);
    char record[2 * HAK_BYTES + HAK_NAME + 40];
    // save time and user as plain fields. hex-encode each body byte so a
    // multiline message still takes up exactly one line in the file.
    size_t n = (size_t)snprintf(record, sizeof(record), "%jd\t%s\t", (intmax_t)time(NULL), user);
    const char *digits = "0123456789abcdef";
    for (size_t i = 0; bytes[i]; i++) {
        unsigned char byte = (unsigned char)bytes[i];
        record[n++] = digits[byte >> 4];
        record[n++] = digits[byte & 15];
    }
    record[n++] = '\n';

    // remember the old end so a failed write can roll back a partial record.
    // print the readable body only after the append succeeds.
    off_t end = lseek(log, 0, SEEK_END);
    if (end >= 0 && hak_write_all(log, record, n)) {
        printf("HakD saved a message from %s:\n%s\n", user, bytes);
        // show it right away even if stdout is going into a pipe and stdio wants
        // to hold onto the output until it feels like doing something.
        fflush(stdout);
        return '+';
    }
    // if we can't put the log back how it was, stop serving before adding more records.
    if (end < 0 || ftruncate(log, end) < 0)
        running = 0;
    perror("HakD writing history");
    return '!';
}

//MARK: pick and open the room folder
static bool enter_room(const char *room, bool shared)
{
    // private rooms get a directory automatically. a shared room needs its group
    // and permissions set ahead of time so we open the room people agreed to share.
    if (!shared && mkdir(room, 0700) < 0 && errno != EEXIST)
        return false;
    // open the directory itself, check who owns it, then use it as the working
    // directory. now both room files can use short relative names.
    int dir = open(room, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    if (dir < 0)
        return false;
    struct stat st;
    bool ok = fstat(dir, &st) == 0 && st.st_uid == geteuid() &&
        !(st.st_mode & 0022);
    if (ok)
        ok = fchdir(dir) == 0;
    close(dir);
    if (!ok)
        errno = EACCES;
    return ok;
}

//MARK: open all.chat and call dibs
static int open_log(bool shared, gid_t group)
{
    // the daemon owns appending to this regular file. take the lock before doing
    // anything with the socket so a second hakd can't steal the same room.
    int log = open(HAK_LOG, O_RDWR | O_CREAT | O_APPEND | O_NOFOLLOW | O_NONBLOCK, 0600);
    if (log < 0)
        return -1;
    struct stat st;
    // in shared mode the group can read the history. the owner gets to write it.
    if (fstat(log, &st) != 0 || !S_ISREG(st.st_mode) || st.st_uid != geteuid() ||
        st.st_nlink != 1 || flock(log, LOCK_EX | LOCK_NB) != 0 ||
        (shared && st.st_gid != group && fchown(log, (uid_t)-1, group) != 0) ||
        fchmod(log, shared ? 0640 : 0600) != 0) {
        close(log);
        return -1;
    }
    // if the last HakD faceplanted mid-write, separate its leftover from the next message
    char last;
    if (st.st_size > 0 && (pread(log, &last, 1, st.st_size - 1) != 1 ||
        (last != '\n' && !hak_write_all(log, "?\n", 2)))) {
        close(log);
        return -1;
    }
    return log;
}

//MARK: set up hakd.sock
static int open_listener(bool shared, gid_t group)
{
    struct stat st;
    // a killed daemon can leave a socket behind. we already have the room lock,
    // so clean up an old socket we own and leave other kinds of files alone.
    if (lstat(HAK_SOCKET, &st) == 0) {
        if (!S_ISSOCK(st.st_mode) || st.st_uid != geteuid() || unlink(HAK_SOCKET) != 0) {
            fprintf(stderr, "HakD won't replace %s\n", HAK_SOCKET);
            return -1;
        }
    } else if (errno != ENOENT) {
        return -1;
    }
    struct sockaddr_un address;
    if (!hak_address(".", &address))
        return -1;
    // bind gives the socket a name in the room. listen lets the OS queue up
    // connections while we're busy dealing with the current one.
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;
    if (bind(fd, (struct sockaddr *)&address, sizeof(address)) != 0) {
        close(fd);
        return -1;
    }
    // give the room group permission to connect in shared mode. private sockets
    // keep the permissions on the daemon's account.
    if ((shared && (lstat(HAK_SOCKET, &st) != 0 ||
        (st.st_gid != group && chown(HAK_SOCKET, (uid_t)-1, group) != 0))) ||
        chmod(HAK_SOCKET, shared ? 0660 : 0600) != 0 || listen(fd, 12) != 0) {
        close(fd);
        unlink(HAK_SOCKET);
        return -1;
    }
    return fd;
}

//MARK: start hakd
int main(int argc, char **argv)
{
    setlocale(LC_CTYPE, "");
    bool shared = false;
    // the env or UID picks the default. --room is an explicit override for hakd.
    const char *room = hak_default_room();
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--shared")) {
            shared = true;
        } else if (!strcmp(argv[i], "--room") && i + 1 < argc) {
            room = argv[++i];
        } else {
            printf("Usage: hakd [--room DIR] [--shared]\n");
            return !strcmp(argv[i], "--help") ? 0 : 1;
        }
    }

    // catch overlong paths up front. we bind with a relative name below, but
    // the client needs the path with the room directory in it.
    struct sockaddr_un check;
    if (!hak_address(room, &check)) {
        fprintf(stderr, "Room path is too long for a Unix socket. Try a shorter path.\n");
        return 1;
    }
    // files start private until we explicitly set their permissions.
    umask(0077);
    if (!enter_room(room, shared)) {
        perror("HakD opening room directory...");
        return 1;
    }
    struct stat dir;
    if (stat(".", &dir) != 0) {
        perror("HakD reading room permissions...");
        return 1;
    }
    int log = open_log(shared, dir.st_gid);
    if (log < 0) {
        fprintf(stderr, "Can't open room history. Check permissions or another running HakD.\n");
        return 1;
    }

    // ctrl-c and kill get us out through the same cleanup. ignore SIGPIPE so a
    // client closing early doesn't take the entire room down with it.
    struct sigaction stop = {0};
    stop.sa_handler = stop_running;
    sigemptyset(&stop.sa_mask);
    sigaction(SIGINT, &stop, NULL);
    sigaction(SIGTERM, &stop, NULL);
    signal(SIGPIPE, SIG_IGN);
    int listener = open_listener(shared, dir.st_gid);
    if (listener < 0) {
        perror("HakD opening room socket");
        close(log);
        return 1;
    }
    printf("HakD listening in %s\n", room);
    fflush(stdout);
    int result = 0;
    //MARK: accept and save msgs
    // TODO: poll multiple clients. for now you get one daemon and its undivided attention.
    while (running) {
        // wait for a new connection. the timeout gives the loop a chance to notice
        // the stop flag even when the chat is having a very exciting night.
        struct pollfd input = {listener, POLLIN, 0};
        int ready = poll(&input, 1, 250);
        if (ready == 0 || (ready < 0 && errno == EINTR))
            continue;
        int fd = ready < 0 ? -1 : accept(listener, NULL, NULL);
        if (fd < 0) {
            if (errno == EINTR)
                continue;
            perror("HakD accepting a message");
            result = 1;
            break;
        }
        // handle one submission, send the one-byte result, then close its connection.
        char reply = save_message(log, fd);
        if (!running && reply == '!')
            result = 1;
        hak_write_all(fd, &reply, 1);
        close(fd);
    }
    //MARK: clean up when we quit
    // the socket belongs to this run. all.chat stays on disk for the next run.
    close(listener);
    unlink(HAK_SOCKET);
    close(log);
    return result;
}
