/* Real engine.c with fake ML/filesystem adapters. No weights, audio or network. */
#include "engine.h"
#include "assets.h"
#include "speech_asset.h"
#include "verify.h"
#include "transcribe.h"
#include "transcribe/vad.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct transcribe_session { int unused; };
struct transcribe_model { int unused; };
struct transcribe_vad_session { int unused; };
enum { SECOND = 16000, LONG = 79 * SECOND };
static struct transcribe_session asr;
static struct transcribe_model model;
static struct transcribe_vad_session vad;
static int fail_stage, cancelled, segments, malformed, cancel_in_vad, cancel_after_result;
static int asr_runs, vad_runs, model_loaded, vad_loaded, asr_loaded;
static int model_freed, vad_freed, asr_freed;
static const float *recording;
static size_t recording_frames;
static struct { size_t start, frames; } pieces[8];
static int only_loud_is_speech, loud, stream_frames;
static size_t fed;
static float probabilities[LONG / 512 + 1];
static const char *reply;
static transcribe_abort_callback gate_abort;
static void *gate_userdata;

static void reset(void)
{
    fail_stage = cancelled = malformed = cancel_in_vad = cancel_after_result = 0;
    asr_runs = vad_runs = model_loaded = vad_loaded = asr_loaded = 0;
    model_freed = vad_freed = asr_freed = 0;
    segments = 1;
    only_loud_is_speech = 0;
    fed = 0;
    reply = "thank you";
}
static int stop(void *unused) { (void)unused; return cancelled; }
char *mika_asset_path(const char *relative)
{
    assert(strcmp(relative, "speech/" MIKA_VAD_FILE) == 0);
    if (fail_stage == 2) { return NULL; }
    char *path = malloc(8);
    assert(path);
    memcpy(path, "vad.bin", 8);
    return path;
}
int mika_model_verify(const char *path, uint64_t bytes, const char *hash)
{
    assert(strcmp(path, "vad.bin") == 0 && bytes == MIKA_VAD_BYTES && strcmp(hash, MIKA_VAD_SHA256) == 0);
    return fail_stage == 3 ? MIKA_MODEL_INVALID : fail_stage == 4 ? 130 : MIKA_MODEL_VALID;
}
void transcribe_log_set(void (*callback)(transcribe_log_level, const char *, void *), void *data) { (void)callback; (void)data; }
transcribe_status transcribe_init_backends_default(void) { return fail_stage == 1 ? TRANSCRIBE_ERR_INVALID_ARG : TRANSCRIBE_OK; }
const char *transcribe_status_string(int status) { (void)status; return "test status"; }
void transcribe_model_load_params_init(struct transcribe_model_load_params *p) { memset(p, 0, sizeof(*p)); }
transcribe_status transcribe_model_load_file(const char *path, const struct transcribe_model_load_params *p, struct transcribe_model **out)
{
    assert(strcmp(path, "vad.bin") == 0 && p->backend == TRANSCRIBE_BACKEND_CPU);
    if (fail_stage == 5) { return TRANSCRIBE_ERR_INVALID_ARG; }
    *out = &model; ++model_loaded; return TRANSCRIBE_OK;
}
void transcribe_model_free(struct transcribe_model *p)
{
    if (p) { assert(p == &model && vad_freed == vad_loaded); ++model_freed; }
}
void transcribe_vad_session_params_init(struct transcribe_vad_session_params *p) { memset(p, 0, sizeof(*p)); }
transcribe_status transcribe_vad_session_init(struct transcribe_model *m, const struct transcribe_vad_session_params *p, struct transcribe_vad_session **out)
{
    assert(m == &model && p->n_threads == 1);
    if (fail_stage == 6) { return TRANSCRIBE_ERR_INVALID_ARG; }
    *out = &vad; ++vad_loaded; return TRANSCRIBE_OK;
}
void transcribe_vad_session_free(struct transcribe_vad_session *p) { if (p) { assert(p == &vad); ++vad_freed; } }
void transcribe_vad_set_abort_callback(struct transcribe_vad_session *p, transcribe_abort_callback callback, void *data)
{
    assert(p == &vad); gate_abort = callback; gate_userdata = data;
}
transcribe_status transcribe_open(const char *path, const struct transcribe_model_load_params *load, const struct transcribe_session_params *p, struct transcribe_session **out)
{
    (void)p; assert(strcmp(path, "asr.gguf") == 0 && load->backend == TRANSCRIBE_BACKEND_CPU);
    if (fail_stage == 7) { return TRANSCRIBE_ERR_INVALID_ARG; }
    *out = &asr; ++asr_loaded; return TRANSCRIBE_OK;
}
void transcribe_session_free(struct transcribe_session *p) { if (p) { assert(p == &asr); ++asr_freed; } }
void transcribe_set_abort_callback(struct transcribe_session *p, transcribe_abort_callback cb, void *data)
{
    assert(p == &asr && cb == gate_abort && data == gate_userdata);
}
void transcribe_vad_params_init(struct transcribe_vad_params *p) { p->threshold = .5; p->min_speech_ms = 250; }
void transcribe_vad_result_init(struct transcribe_vad_result *p) { memset(p, 0, sizeof(*p)); }
static float speech_probability(float sample)
{
    if (!only_loud_is_speech) { return segments > 0 ? .9f : 0; }
    return sample > .4f ? .9f : sample > .25f ? .3f : .05f;
}
transcribe_status transcribe_vad_run(struct transcribe_vad_session *p, const float *pcm, int frames, const struct transcribe_vad_params *params)
{
    assert(p == &vad && params->min_speech_ms == 0 && (params->threshold == .5 || params->threshold == .2));
    assert(pcm >= recording && pcm + frames <= recording + recording_frames);
    loud = stream_frames = 0;
    for (int i = 0; i < frames; ++i) { loud |= speech_probability(pcm[i]) >= (float)params->threshold; }
    ++vad_runs;
    if (cancel_in_vad) { cancelled = 1; assert(gate_abort(gate_userdata)); return TRANSCRIBE_ERR_ABORTED; }
    return fail_stage == 8 ? TRANSCRIBE_ERR_INVALID_ARG : TRANSCRIBE_OK;
}
transcribe_status transcribe_vad_stream_feed(struct transcribe_vad_session *p, const float *pcm, int frames)
{
    /* Every sample once, in order, in whole Silero frames. */
    assert(p == &vad && pcm == recording + fed && frames > 0 && frames % 512 == 0);
    fed += (size_t)frames;
    stream_frames = frames / 512;
    for (int i = 0; i < stream_frames; ++i) {
        probabilities[i] = 0;
        for (int j = 0; j < 512; ++j) {
            float probability = speech_probability(pcm[i * 512 + j]);
            if (probability > probabilities[i]) { probabilities[i] = probability; }
        }
    }
    if (cancel_in_vad) { cancelled = 1; return TRANSCRIBE_ERR_ABORTED; }
    return fail_stage == 8 ? TRANSCRIBE_ERR_INVALID_ARG : TRANSCRIBE_OK;
}
const float *transcribe_vad_probs(const struct transcribe_vad_session *p) { assert(p == &vad); return probabilities; }
transcribe_status transcribe_vad_get_result(const struct transcribe_vad_session *p, struct transcribe_vad_result *out)
{
    assert(p == &vad); out->n_segments = only_loud_is_speech && !loud ? 0 : segments; out->n_probs = malformed ? 0 : stream_frames ? stream_frames : 4;
    if (cancel_after_result) { cancelled = 1; }
    return fail_stage == 9 ? TRANSCRIBE_ERR_INVALID_ARG : TRANSCRIBE_OK;
}
void transcribe_run_params_init(struct transcribe_run_params *p) { memset(p, 0, sizeof(*p)); }
transcribe_status transcribe_run(struct transcribe_session *p, const float *pcm, int frames, const struct transcribe_run_params *params)
{
    assert(p == &asr && strcmp(params->language, "en") == 0 && asr_runs < 8);
    pieces[asr_runs].start = (size_t)(pcm - recording);
    pieces[asr_runs].frames = (size_t)frames;
    ++asr_runs;
    return fail_stage == 10 ? TRANSCRIBE_ERR_INVALID_ARG :
           fail_stage == 11 ? TRANSCRIBE_ERR_OUTPUT_TRUNCATED : TRANSCRIBE_OK;
}
const char *transcribe_full_text(struct transcribe_session *p) { assert(p == &asr); return reply; }
static MikaEngine *opened(void)
{
    MikaEngine *engine = NULL;
    reset();
    assert(mika_engine_open("asr.gguf", stop, NULL, &engine) == 0);
    return engine;
}
static void closed(MikaEngine *engine)
{
    mika_engine_close(engine);
    assert(asr_loaded == asr_freed && vad_loaded == vad_freed && model_loaded == model_freed);
}

/* One second short of 80 with a quiet tenth at 33 and 63.2 seconds. The second piece
   would start at 33 s, so its own search covers 63 to 68 s. */
static void check_long_recording(float *pcm)
{
    for (size_t i = 0; i < LONG; ++i) { pcm[i] = .5f; }
    for (size_t i = 0; i < 1600; ++i) { pcm[33 * SECOND + i] = .1f; pcm[63 * SECOND + 3200 + i] = .1f; }
    recording = pcm;
    recording_frames = LONG;
    char *text = NULL;
    /* Growing input makes the same cuts, no earlier than the audio allows. */
    for (int growing = 0; growing < 2; ++growing) {
        MikaEngine *engine = opened(); only_loud_is_speech = 1;
        for (size_t frames = 0; growing && frames < LONG; frames += 777) {
            assert(mika_engine_advance(engine, pcm, frames) == 0);
            assert(asr_runs == (frames > 35 * SECOND) + (frames > 68 * SECOND));
        }
        assert(mika_engine_finish(engine, pcm, LONG, &text) == 0);
        assert(strcmp(text, "thank you thank you thank you") == 0 && asr_runs == 3 && vad_runs == !growing);
        assert(pieces[0].start == 0 && pieces[0].frames == 33 * SECOND);
        assert(pieces[1].start == 33 * SECOND && pieces[1].frames == 30 * SECOND + 3200);
        assert(pieces[2].start == 63 * SECOND + 3200 && pieces[2].frames == LONG - pieces[2].start);
        closed(engine);
    }
    /* Exactly 35 seconds is one piece. */
    MikaEngine *engine = opened();
    assert(mika_engine_finish(engine, pcm, 35 * SECOND, &text) == 0 && asr_runs == 1);
    closed(engine);
    /* Speech too quiet for the detector still reaches the model, before and after
       speech that it does detect. */
    for (size_t i = 0; i < LONG; ++i) { if (i < 33 * SECOND || i >= 64 * SECOND) { pcm[i] = .2f; } }
    for (int growing = 0; growing < 2; ++growing) {
        engine = opened(); only_loud_is_speech = 1;
        if (growing) { assert(mika_engine_advance(engine, pcm, 36 * SECOND) == 0 && asr_runs == 1); }
        /* While recording, the detector has heard the speech from 33 seconds on. */
        assert(mika_engine_timings(engine).speech_admitted == growing);
        assert(mika_engine_finish(engine, pcm, LONG, &text) == 0 && asr_runs == 3);
        assert(strcmp(text, "thank you thank you thank you") == 0);
        closed(engine);
    }
    /* Text from before Enter is discarded if there was no speech after all. */
    engine = opened(); segments = 0;
    assert(mika_engine_advance(engine, pcm, 36 * SECOND) == 0 && asr_runs == 1);
    assert(mika_engine_finish(engine, pcm, LONG, &text) == 3 && !text && asr_runs == 1);
    closed(engine);
    /* A digitally silent piece is skipped unless it contains speech. */
    for (size_t i = 0; i < LONG; ++i) { pcm[i] = i < 33 * SECOND || i >= 64 * SECOND ? .5f : 0; }
    pcm[40 * SECOND] = .1f;
    for (int speech = 0; speech < 2; ++speech) {
        if (speech) { pcm[40 * SECOND] = .5f; }
        engine = opened(); only_loud_is_speech = 1;
        assert(mika_engine_finish(engine, pcm, LONG, &text) == 0 && asr_runs == 2 + speech);
        assert(pieces[0].frames == 33 * SECOND && pieces[1 + speech].start == 63 * SECOND);
        closed(engine);
    }
    /* Equally quiet everywhere: the earliest cut wins. */
    for (size_t i = 0; i < LONG; ++i) { pcm[i] = 0; }
    engine = opened();
    assert(mika_engine_advance(engine, pcm, 36 * SECOND) == 0 && asr_runs == 1 && pieces[0].frames == 30 * SECOND);
    /* Failure and cancellation part-way are reported, not skipped. */
    fail_stage = 10;
    assert(mika_engine_advance(engine, pcm, 66 * SECOND) == 1 && asr_runs == 2);
    fail_stage = 0; cancelled = 1;
    assert(mika_engine_finish(engine, pcm, LONG, &text) == 130 && !text && asr_runs == 2);
    closed(engine);
}

static void fill(float *pcm, double from, double to, float level)
{
    for (size_t i = (size_t)(from * SECOND); i < (size_t)(to * SECOND); ++i) { pcm[i] = level; }
}

/* Dictate the first part of the recording in 50 ms steps. */
static MikaEngine *dictated(const float *pcm, double seconds, const char *answer)
{
    MikaEngine *engine = opened();
    only_loud_is_speech = 1;
    reply = answer;
    for (size_t frames = 0; frames <= (size_t)(seconds * SECOND); frames += 800) {
        assert(mika_engine_advance(engine, pcm, frames) == 0);
    }
    return engine;
}
static void finished(MikaEngine *engine, const float *pcm, double seconds, int runs, const char *expected)
{
    char *text = NULL;
    assert(mika_engine_finish(engine, pcm, (size_t)(seconds * SECOND), &text) == 0);
    assert(asr_runs == runs && strcmp(text, expected) == 0);
    closed(engine);
}

/* Levels: .5 is speech, .3 may be speech, .1 is noise. */
static void check_pauses(float *pcm)
{
    enum { QUARTER = SECOND / 4 };
    /* 6.4 and 16 seconds are whole Silero frames, so the expected cuts are exact. */
    fill(pcm, 0, 79, .1f);
    fill(pcm, 0, 6.4, .5f);
    recording = pcm;
    recording_frames = LONG;
    closed(dictated(pcm, 6.85, "Thank you."));
    assert(asr_runs == 0); /* Not a pause yet. */
    MikaEngine *engine = dictated(pcm, 8, "Thank you.");
    assert(asr_runs == 1 && pieces[0].start == 0 && pieces[0].frames == 64 * SECOND / 10 + QUARTER);
    finished(engine, pcm, 8, 1, "Thank you."); /* Enter finds the text ready. */
    /* A few more words, even uncertain ones, are never lost. */
    for (int sure = 0; sure < 2; ++sure) {
        fill(pcm, 8, 8.1, sure ? .5f : .3f);
        engine = dictated(pcm, 9, "Thank you.");
        assert(asr_runs == 1); /* Too little to redo the draft. */
        finished(engine, pcm, 9, 2, "Thank you.");
        assert(pieces[1].start == 0 && pieces[1].frames == 9 * SECOND);
    }
    fill(pcm, 8, 9.6, .5f);
    engine = dictated(pcm, 11, "Thank you.");
    assert(asr_runs == 2 && pieces[1].start == 0 && pieces[1].frames == 96 * SECOND / 10 + QUARTER);
    finished(engine, pcm, 11, 2, "Thank you.");
    /* A long enough piece ends in a pause, but only after a sentence. */
    fill(pcm, 0, 16, .5f);
    fill(pcm, 16, 79, .1f);
    fill(pcm, 17, 22.4, .5f);
    static const char *const unfinished[] = {"thank you", "Thank you...", ".", ""};
    for (size_t i = 0; i < sizeof(unfinished) / sizeof(*unfinished); ++i) {
        engine = dictated(pcm, 24, unfinished[i]);
        assert(asr_runs == 2 && pieces[1].start == 0);
        closed(engine);
    }
    engine = dictated(pcm, 24, "Thank you?");
    assert(asr_runs == 2 && pieces[0].frames == 16 * SECOND + QUARTER);
    assert(pieces[1].start == pieces[0].frames && pieces[1].frames == 64 * SECOND / 10);
    finished(engine, pcm, 24, 2, "Thank you? Thank you?");
    /* Short noise after the last word is dropped. Longer audio could be speech that is
       too quiet for the detector. */
    fill(pcm, 17, 22.4, .1f);
    finished(dictated(pcm, 20, "Thank you."), pcm, 20, 1, "Thank you.");
    finished(dictated(pcm, 23, "Thank you."), pcm, 23, 2, "Thank you. Thank you.");
    fill(pcm, 0, 33, .5f);
    engine = opened(); only_loud_is_speech = 1;
    finished(engine, pcm, 36, 1, "thank you");
    /* Nothing is drafted before certain speech. */
    fill(pcm, 0, 6, .3f);
    fill(pcm, 6, 33, .1f);
    closed(dictated(pcm, 8, "Thank you."));
    assert(asr_runs == 0);
    for (int kind = 0; kind < 4; ++kind) {
        engine = opened();
        if (kind == 0) { fail_stage = 8; }
        if (kind == 1) { fail_stage = 9; }
        if (kind == 2) { malformed = 1; }
        if (kind == 3) { cancel_in_vad = 1; }
        assert(mika_engine_advance(engine, pcm, SECOND) == (kind == 3 ? 130 : 1) && asr_runs == 0);
        closed(engine);
    }
}

int main(void)
{
    float pcm[1600];
    for (size_t i = 0; i < 1600; ++i) { pcm[i] = .5f; }
    recording = pcm;
    recording_frames = 1600;
    for (int stage = 1; stage <= 7; ++stage) {
        reset(); fail_stage = stage;
        MikaEngine *engine = NULL;
        assert(mika_engine_open("asr.gguf", stop, NULL, &engine) == (stage == 4 ? 130 : 1));
        assert(!engine); closed(engine);
    }
    reset(); cancelled = 1;
    MikaEngine *engine = NULL;
    assert(mika_engine_open("asr.gguf", stop, NULL, &engine) == 130 && !engine);
    char *text = NULL;
    engine = opened();
    assert(mika_engine_finish(engine, pcm, 1600, &text) == 0 && strcmp(text, "thank you") == 0);
    assert(asr_runs == 1 && vad_runs == 1 && mika_engine_timings(engine).speech_admitted == 1);
    closed(engine);
    engine = opened(); segments = 0;
    assert(mika_engine_finish(engine, pcm, 1600, &text) == 3 && !text && asr_runs == 0);
    assert(mika_engine_timings(engine).inference_ms == 0 && !mika_engine_timings(engine).speech_admitted);
    closed(engine);
    for (int stage = 8; stage <= 10; ++stage) {
        engine = opened(); fail_stage = stage;
        assert(mika_engine_finish(engine, pcm, 1600, &text) == 1 && !text);
        closed(engine);
    }
    /* Output cut short is still returned: losing a whole dictation is worse. */
    engine = opened(); fail_stage = 11;
    assert(mika_engine_finish(engine, pcm, 1600, &text) == 0 && strcmp(text, "thank you") == 0);
    closed(engine);
    engine = opened(); malformed = 1;
    assert(mika_engine_finish(engine, pcm, 1600, &text) == 1 && !text);
    malformed = 0; segments = -1;
    assert(mika_engine_finish(engine, pcm, 1600, &text) == 1 && !text);
    segments = 1; cancel_in_vad = 1;
    assert(mika_engine_finish(engine, pcm, 1600, &text) == 130 && !text);
    cancelled = cancel_in_vad = 0; cancel_after_result = 1;
    assert(mika_engine_finish(engine, pcm, 1600, &text) == 130 && !text && asr_runs == 0);
    cancelled = cancel_after_result = 0;
    int previous_vad = vad_runs;
    assert(mika_engine_finish(engine, NULL, 1600, &text) == 1);
    assert(mika_engine_finish(engine, pcm, 1599, &text) == 1);
    assert(mika_engine_finish(engine, pcm, (size_t)INT_MAX + 1u, &text) == 1);
    assert(vad_runs == previous_vad);
    closed(engine);
    float *samples = malloc(LONG * sizeof(*samples));
    assert(samples);
    check_long_recording(samples);
    check_pauses(samples);
    free(samples);
    puts("PASS: speech admission, silent pieces, cuts, drafts in pauses, failure cleanup, no-speech, cancellation and original PCM");
    return 0;
}
