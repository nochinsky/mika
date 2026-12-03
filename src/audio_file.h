#ifndef MIKA_AUDIO_FILE_H
#define MIKA_AUDIO_FILE_H

#include <stddef.h>

/* Decode a WAV, FLAC or MP3 file (UTF-8 path) to mono 16 kHz float PCM.
 * Files longer than the recording limit are rejected, never truncated.
 * Returns 0 with *samples owned by the caller (free), 130 if interrupted, or 1
 * after printing a diagnostic that names no file contents. */
int mika_audio_file_load(const char *path, float **samples, size_t *frames);

#endif
