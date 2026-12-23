#include "engine.h"
#include "assets.h"
#include "platform.h"
#include "speech_asset.h"
#include "verify.h"
#include "transcribe.h"
#include "transcribe/vad.h"

#include <float.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The speech model's own rule for long audio: pieces of up to 35 seconds, cut at the
 * quietest tenth of a second in their last five. A cut depends only on earlier audio,
 * so a piece can be transcribed while the rest is still being recorded. */
enum { PIECE_FRAMES = 35 * 16000, SEARCH_FRAMES = 5 * 16000, WINDOW_FRAMES = 1600 };

/* While recording, a pause is a chance to get ahead. The model needs context, so a
 * piece ends there only if it is long enough and the model ended a sentence. */
enum { PAUSE_FRAMES = 8000, SENTENCE_FRAMES = 15 * 16000 };

/* Alone, the noise after the last word would become an invented one. */
enum { NOISE_FRAMES = 5 * 16000 };

enum { VAD_FRAMES = 512 }; /* Silero judges this many at a time. */

struct MikaEngine {
    struct transcribe_session *session;
    struct transcribe_model *vad_model;
    struct transcribe_vad_session *vad;
    MikaCancelled cancelled;
    void *userdata;
    MikaEngineTimings timings;
    size_t listened;    /* Frames checked for pauses while recording. */
    size_t voice_end;   /* End of the last of them that may contain speech. */
    size_t transcribed; /* Frames already in text. */
    size_t drafted;     /* Frames after those that the last result covers. */
    int recognized, cut_short; /* The last result: is there one, is it incomplete. */
    char *text;
    int truncated;
};

static void engine_log(transcribe_log_level level, const char *message, void *userdata)
{
    (void)userdata;
    if (level == TRANSCRIBE_LOG_LEVEL_ERROR) {
        mika_status_clear();
        fputs(message, stderr);
    }
}

static bool engine_abort(void *userdata)
{
    MikaEngine *engine = userdata;
    return mika_cancelled() || (engine->cancelled && engine->cancelled(engine->userdata));
}

static int engine_failure(transcribe_status status, const char *operation)
{
    mika_error("cannot %s: %s.", operation, transcribe_status_string((int)status));
    return 1;
}

int mika_engine_open(const char *model_path, MikaCancelled cancelled, void *userdata,
                     MikaEngine **out)
{
    *out = NULL;
    MikaEngine *engine = calloc(1, sizeof(*engine));
    if (!engine) {
        mika_error("not enough memory to create an inference session.");
        return 1;
    }
    engine->cancelled = cancelled;
    engine->userdata = userdata;
    int result = 1;
    char *vad_path = NULL;
    if (engine_abort(engine)) { result = 130; goto failed; }
    transcribe_log_set(engine_log, NULL);
    transcribe_status status = transcribe_init_backends_default();
    if (status != TRANSCRIBE_OK) { engine_failure(status, "initialize packaged CPU backends"); goto failed; }
    vad_path = mika_asset_path("speech/" MIKA_VAD_FILE);
    int verified = vad_path ? mika_model_verify(vad_path, MIKA_VAD_BYTES, MIKA_VAD_SHA256) : MIKA_MODEL_IO_ERROR;
    if (verified == 130 || engine_abort(engine)) { result = 130; goto failed; }
    if (verified != MIKA_MODEL_VALID) {
        mika_error("speech-detection data is missing or damaged. Reinstall Mika; no transcript produced.");
        goto failed;
    }
    struct transcribe_model_load_params load;
    transcribe_model_load_params_init(&load);
    load.backend = TRANSCRIBE_BACKEND_CPU;
    status = transcribe_model_load_file(vad_path, &load, &engine->vad_model);
    if (status != TRANSCRIBE_OK) { engine_failure(status, "load speech detection"); goto failed; }
    struct transcribe_vad_session_params session;
    transcribe_vad_session_params_init(&session);
    session.n_threads = 1;
    status = transcribe_vad_session_init(engine->vad_model, &session, &engine->vad);
    if (status != TRANSCRIBE_OK) { engine_failure(status, "initialize speech detection"); goto failed; }
    transcribe_vad_set_abort_callback(engine->vad, engine_abort, engine);
    if (engine_abort(engine)) { result = 130; goto failed; }
    status = transcribe_open(model_path, &load, NULL, &engine->session);
    if (status != TRANSCRIBE_OK) { engine_failure(status, "load speech model"); goto failed; }
    transcribe_set_abort_callback(engine->session, engine_abort, engine);
    if (engine_abort(engine)) { result = 130; goto failed; }
    free(vad_path);
    *out = engine;
    return 0;
failed:
    free(vad_path);
    mika_engine_close(engine);
    return result;
}

/* Length of the first piece, or 0 while later audio can still change it. */
static size_t first_piece(const float *pcm, size_t frames)
{
    if (frames <= PIECE_FRAMES) { return 0; }
    size_t quietest = 0;
    double least = DBL_MAX;
    for (size_t start = PIECE_FRAMES - SEARCH_FRAMES; start < PIECE_FRAMES - WINDOW_FRAMES; start += WINDOW_FRAMES) {
        double energy = 0.0;
        for (size_t i = start; i < start + WINDOW_FRAMES; ++i) { energy += (double)pcm[i] * (double)pcm[i]; }
        if (energy < least) { least = energy; quietest = start; }
    }
    return quietest;
}

/* More than half of it would be exact zeros in a 16-bit recording. */
static int mostly_silent(const float *pcm, size_t frames)
{
    size_t silent = 0;
    for (size_t i = 0; i < frames; ++i) { silent += pcm[i] > -0x1p-16f && pcm[i] < 0x1p-16f; }
    return silent > frames / 2;
}

/* Speech at ADMIT is certain enough to print a transcript at all. MAYBE is for not
 * losing words. */
#define ADMIT 0.5
#define MAYBE 0.2

/* *speech is set on success. */
static int detect_speech(MikaEngine *engine, const float *pcm, size_t frames, double threshold, int *speech)
{
    struct transcribe_vad_params gate;
    transcribe_vad_params_init(&gate);
    gate.threshold = threshold;
    /* Admission only: retain brief words, never trim/concatenate speech segments
       or require speech to occupy a fraction of a longer piece. */
    gate.min_speech_ms = 0;
    double started = mika_now();
    transcribe_status status = transcribe_vad_run(engine->vad, pcm, (int)frames, &gate);
    engine->timings.speech_gate_ms += 1000.0 * (mika_now() - started);
    if (engine_abort(engine) || status == TRANSCRIBE_ERR_ABORTED) { return 130; }
    if (status != TRANSCRIBE_OK) { return engine_failure(status, "detect speech"); }
    struct transcribe_vad_result detected;
    transcribe_vad_result_init(&detected);
    status = transcribe_vad_get_result(engine->vad, &detected);
    if (status != TRANSCRIBE_OK) { return engine_failure(status, "read speech detection result"); }
    if (detected.n_segments < 0 || detected.n_probs <= 0 || detected.n_segments > detected.n_probs) {
        mika_error("invalid speech detection result; no transcript produced.");
        return 1;
    }
    *speech = detected.n_segments > 0;
    return engine_abort(engine) ? 130 : 0;
}

/* Follow the recording to notice speech and pauses. */
static int listen(MikaEngine *engine, const float *pcm, size_t frames)
{
    size_t count = (frames - engine->listened) / VAD_FRAMES;
    if (!count) { return 0; }
    double started = mika_now();
    transcribe_status status = transcribe_vad_stream_feed(engine->vad, pcm + engine->listened,
                                                          (int)(count * VAD_FRAMES));
    engine->timings.speech_gate_ms += 1000.0 * (mika_now() - started);
    if (engine_abort(engine) || status == TRANSCRIBE_ERR_ABORTED) { return 130; }
    if (status != TRANSCRIBE_OK) { return engine_failure(status, "detect speech"); }
    struct transcribe_vad_result heard;
    transcribe_vad_result_init(&heard);
    status = transcribe_vad_get_result(engine->vad, &heard);
    if (status != TRANSCRIBE_OK) { return engine_failure(status, "read speech detection result"); }
    const float *speech = transcribe_vad_probs(engine->vad);
    if (!speech || heard.n_probs < 0 || (size_t)heard.n_probs != count) {
        mika_error("invalid speech detection result; no transcript produced.");
        return 1;
    }
    for (size_t i = 0; i < count; ++i) {
        engine->listened += VAD_FRAMES;
        if (speech[i] >= ADMIT) { engine->timings.speech_admitted = 1; }
        if (speech[i] >= MAYBE) { engine->voice_end = engine->listened; }
    }
    return 0;
}

static int recognize(MikaEngine *engine, const float *pcm, size_t frames)
{
    engine->recognized = engine->cut_short = 0;
    if (engine_abort(engine)) { return 130; }
    /* Given digital silence, such as from a muted microphone, the model invents text.
       Skip nothing else: speech can be too quiet for the detector but not the model. */
    if (mostly_silent(pcm, frames)) {
        int speech;
        int result = detect_speech(engine, pcm, frames, ADMIT, &speech);
        if (result || !speech) { return result; }
    }
    struct transcribe_run_params params;
    transcribe_run_params_init(&params);
    params.language = "en";
    double started = mika_now();
    /* Preserve the original piece, including pauses and boundary consonants. */
    transcribe_status status = transcribe_run(engine->session, pcm, (int)frames, &params);
    engine->timings.inference_ms += 1000.0 * (mika_now() - started);
    if (engine_abort(engine) || status == TRANSCRIBE_ERR_ABORTED) { return 130; }
    engine->cut_short = status == TRANSCRIBE_ERR_OUTPUT_TRUNCATED;
    if (status != TRANSCRIBE_OK && !engine->cut_short) { return engine_failure(status, "transcribe recording"); }
    engine->recognized = 1;
    return 0;
}

static const char *last_result(const MikaEngine *engine)
{
    const char *text = engine->recognized ? transcribe_full_text(engine->session) : NULL;
    return text ? text : "";
}

static int ends_sentence(const char *text)
{
    size_t length = strlen(text);
    /* "..." is how the model writes speech that breaks off. */
    return length > 1 && strchr(".?!", text[length - 1]) && text[length - 2] != '.';
}

/* Append the last result, which covers this many frames. */
static int keep_result(MikaEngine *engine, size_t frames)
{
    engine->transcribed += frames;
    engine->drafted = 0;
    engine->truncated |= engine->cut_short;
    const char *piece = last_result(engine);
    size_t length = engine->text ? strlen(engine->text) : 0, added = strlen(piece);
    if (!added) { return 0; }
    char *text = realloc(engine->text, length + added + 2);
    if (!text) {
        mika_error("not enough memory for the transcript.");
        return 1;
    }
    if (length) { text[length++] = ' '; }
    memcpy(text + length, piece, added + 1);
    engine->text = text;
    return 0;
}

static int transcribe_pieces(MikaEngine *engine, const float *pcm, size_t frames)
{
    size_t piece;
    while ((piece = first_piece(pcm + engine->transcribed, frames - engine->transcribed)) != 0) {
        int result = recognize(engine, pcm + engine->transcribed, piece);
        if (!result) { result = keep_result(engine, piece); }
        if (result) { return result; }
    }
    return 0;
}

int mika_engine_advance(MikaEngine *engine, const float *pcm, size_t frames)
{
    int result = listen(engine, pcm, frames);
    if (!result) { result = transcribe_pieces(engine, pcm, frames); }
    if (result || !engine->timings.speech_admitted || engine->voice_end <= engine->transcribed ||
        engine->listened - engine->voice_end < PAUSE_FRAMES) { return result; }
    /* Draft what was said so far: Enter may be next. Redo it only for a quarter more
       speech, so that many short pauses do not cost much. */
    size_t spoken = engine->voice_end - engine->transcribed;
    if (4 * spoken < 5 * engine->drafted) { return 0; }
    size_t piece = spoken + PAUSE_FRAMES / 2;
    result = recognize(engine, pcm + engine->transcribed, piece);
    if (result) { return result; }
    engine->drafted = piece;
    return piece >= SENTENCE_FRAMES && ends_sentence(last_result(engine)) ? keep_result(engine, piece) : 0;
}

int mika_engine_finish(MikaEngine *engine, const float *pcm, size_t frames, char **text)
{
    *text = NULL;
    if (!pcm || frames < 1600 || frames > INT_MAX) {
        mika_error("recording must contain at least 0.1 seconds of audio.");
        return 1;
    }
    int result = 0, speech = 0;
    if (!engine->timings.speech_admitted) {
        result = detect_speech(engine, pcm, frames, ADMIT, &speech);
        if (!result && !speech) { result = 3; }
        engine->timings.speech_admitted = speech;
    }
    if (!result && engine->drafted) {
        size_t covered = engine->transcribed + engine->drafted;
        result = detect_speech(engine, pcm + covered, frames - covered, MAYBE, &speech);
        if (!result && !speech) { result = keep_result(engine, engine->drafted); }
    }
    if (!result) { result = transcribe_pieces(engine, pcm, frames); }
    size_t rest = frames - engine->transcribed;
    if (!result && engine->transcribed && rest <= NOISE_FRAMES) {
        result = detect_speech(engine, pcm + engine->transcribed, rest, MAYBE, &speech);
        if (!speech) { rest = 0; }
    }
    if (!result && rest) {
        result = recognize(engine, pcm + engine->transcribed, rest);
        if (!result) { result = keep_result(engine, rest); }
    }
    if (result) { return result; }
    if (engine->truncated) {
        /* One piece hit the output limit; the text of every piece is still
           available. Never lose a dictation, but never hide the gap. */
        mika_error("part of the recording could not be fully transcribed; "
                   "the transcript may be incomplete or repeat itself.");
    }
    *text = engine->text;
    return 0;
}

MikaEngineTimings mika_engine_timings(const MikaEngine *engine)
{
    return engine ? engine->timings : (MikaEngineTimings){0};
}

void mika_engine_close(MikaEngine *engine)
{
    if (engine) {
        transcribe_session_free(engine->session);
        transcribe_vad_session_free(engine->vad);
        transcribe_model_free(engine->vad_model);
        free(engine->text);
        free(engine);
    }
}
