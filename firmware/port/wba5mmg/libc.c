/* What newlib asks of the WBA5MMG's image: the heap that ST's Zigbee library allocates from,
 * between the linker's _heap_start and _heap_end (agni.ld); no files and no console. An abort, from
 * an assertion of ST's middleware, waits for the watchdog; so does the assertion that ST's
 * libraries call by the ARM's own name, which newlib-nano does not define. */

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/stat.h>

extern uint8_t _heap_start[], _heap_end[];

void *_sbrk(ptrdiff_t n);
int _close(int fd);
int _fstat(int fd, struct stat *st);
int _isatty(int fd);
int _lseek(int fd, int at, int whence);
int _read(int fd, char *buf, int n);
int _write(int fd, const char *buf, int n);
int _kill(int pid, int sig);
int _getpid(void);
void _exit(int code);
void __aeabi_assert(const char *expr, const char *file, int line);

void *_sbrk(ptrdiff_t n)
{
    static uint8_t *end = _heap_start;
    if (n > _heap_end - end || n < _heap_start - end) {
        errno = ENOMEM;
        return (void *)-1;
    }
    uint8_t *was = end;
    end += n;
    return was;
}

int _close(int fd) { (void)fd; return -1; }
int _fstat(int fd, struct stat *st)
{
    (void)fd;
    st->st_mode = S_IFCHR;
    return 0;
}
int _isatty(int fd) { (void)fd; return 1; }
int _lseek(int fd, int at, int whence) { (void)fd; (void)at; (void)whence; return 0; }
int _read(int fd, char *buf, int n) { (void)fd; (void)buf; (void)n; return 0; }
int _write(int fd, const char *buf, int n) { (void)fd; (void)buf; return n; }
int _kill(int pid, int sig)
{
    (void)pid; (void)sig;
    errno = EINVAL;
    return -1;
}
int _getpid(void) { return 1; }
void _exit(int code)
{
    (void)code;
    for (;;) {}
}

void __aeabi_assert(const char *expr, const char *file, int line)
{
    (void)expr; (void)file; (void)line;
    for (;;) {}
}
