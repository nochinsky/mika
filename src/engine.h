#ifndef MIKA_ENGINE_H
#define MIKA_ENGINE_H

#include <stddef.h>

typedef struct MikaEngine MikaEngine;
typedef int (*MikaCancelled)(void *userdata);
typedef struct {
    double speech_gate_ms, inference_ms;
    int speech_admitted;
} MikaEngineTimings;

/* One engine transcribes one recording, on one thread at a time. The callback
 * runs on that thread and must stay valid until close. Open returns 0, failure 1
 * or abort 130 and clears *out on failure. Close accepts NULL. */
int mika_engine_open(const char *model_path, MikaCancelled cancelled, void *userdata,
                     MikaEngine **out);
/* Transcribe finished pieces and, in a pause, what was said so far. Optional: call it
 * often with the same, growing recording to leave less work for finish. Finish discards
 * the text if no speech is ever detected.
 * Returns 0, failure 1 or abort 130. */
int mika_engine_advance(MikaEngine *engine, const float *pcm, size_t frames);
/* Transcribe the rest of the complete recording, except digitally silent pieces and
 * a few seconds of noise at the end.
 * Returns 0, no speech detected 3, failure 1 or abort 130.
 * *text belongs to the engine until close, may be edited, and is NULL without words.
 * If the model hit its output limit, a warning is printed and the incomplete text is
 * returned as success. */
int mika_engine_finish(MikaEngine *engine, const float *pcm, size_t frames, char **text);
MikaEngineTimings mika_engine_timings(const MikaEngine *engine);
void mika_engine_close(MikaEngine *engine);

#endif
