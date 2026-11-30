/* Minimal newlib system calls. The firmware prints through uart_printf (vsnprintf), so these only keep the
 * C library satisfied; _write sends to the UART so a stray printf still reaches the console. */
#include <errno.h>
#include <sys/stat.h>

#include "uart.h"

int _write(int fd, const char *buf, int len) {
    (void)fd;
    uart_write(buf, (size_t)len);
    return len;
}

int _read(int fd, char *buf, int len) { (void)fd; (void)buf; (void)len; errno = ENOSYS; return -1; }
int _close(int fd) { (void)fd; return -1; }
int _lseek(int fd, int off, int whence) { (void)fd; (void)off; (void)whence; return 0; }
int _fstat(int fd, struct stat *st) { (void)fd; st->st_mode = S_IFCHR; return 0; }
int _isatty(int fd) { (void)fd; return 1; }
