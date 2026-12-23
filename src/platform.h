#ifndef MIKA_PLATFORM_H
#define MIKA_PLATFORM_H

#include <stdint.h>
#include <stdio.h>

typedef struct MikaTerminal MikaTerminal;
typedef struct MikaFileLock MikaFileLock;
typedef struct MikaThread MikaThread;

enum { MIKA_KEY_TIMEOUT = -1, MIKA_KEY_ERROR = -2 };

/* Encoding only: safe for --help without an interactive console. Restored at exit. */
void mika_console_utf8(void);
int mika_platform_init(void);
int mika_cancelled(void);
double mika_now(void);
void mika_sleep(unsigned milliseconds);
/* NULL on failure. Join waits for run to return, then frees the thread. */
MikaThread *mika_thread_start(void (*run)(void *), void *argument);
void mika_thread_join(MikaThread *thread);
int mika_stderr_is_terminal(void);
/* Transient ASCII status on stderr only; silent when redirected. Clear before diagnostics. */
void mika_status_show(const char *message);
void mika_status_clear(void);
/* Clear any status line, then print "mika: ", the message and a newline to stderr. */
#ifdef __GNUC__
__attribute__((format(printf, 1, 2)))
#endif
void mika_error(const char *format, ...);
MikaTerminal *mika_terminal_open(void);
/* An ASCII key, or one of the codes above. Special keys such as arrows are ignored. */
int mika_terminal_key(MikaTerminal *terminal, unsigned timeout_ms);
void mika_terminal_discard_input(MikaTerminal *terminal);
/* Without blocking, consume queued keys: 130 for Esc/Ctrl+C, 1 for a lost terminal, else 0. */
int mika_terminal_poll_cancel(MikaTerminal *terminal);
void mika_terminal_close(MikaTerminal *terminal);

/* All application paths are UTF-8, including on Windows. Caller frees strings. */
char *mika_path_join(const char *directory, const char *name);
char *mika_model_directory(void);
int mika_mkdirs(const char *directory);
FILE *mika_fopen(const char *path, const char *mode);
#ifdef _WIN32
#include <stddef.h>
/* Copy a path between UTF-8 and the UTF-16 of Windows APIs, or NULL. Caller frees. */
wchar_t *mika_wide_path(const char *text);
char *mika_utf8_path(const wchar_t *wide);
#endif
int mika_file_size(FILE *file, uint64_t *size);
FILE *mika_temp_file(const char *destination, char **path);
int mika_flush_file(FILE *file);
int mika_remove_file(const char *path);
int mika_replace_file(const char *source, const char *destination);
MikaFileLock *mika_lock_acquire(const char *directory);
void mika_lock_release(MikaFileLock *lock);

#endif
