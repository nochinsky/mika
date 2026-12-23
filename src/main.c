#include "audio.h"
#include "audio_file.h"
#include "engine.h"
#include "model.h"
#include "pcm.h"
#include "platform.h"
#include "raw_text.h"
#include "mika_version.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void help(void)
{
    fputs("Mika " MIKA_VERSION " - offline English speech to text\n\n"
          "Usage: mika [--raw] [FILE]\n"
          "       mika --help | --version\n\n"
          "Run mika, speak after 'Listening', then press Enter to transcribe.\n"
          "Esc or Ctrl+C cancels without printing a transcript.\n"
          "The default system microphone is used; select it in your OS sound settings.\n", stdout);
    printf("Recordings are kept in memory, capped at %u minutes, and never saved.\n",
           MIKA_MAX_SECONDS / 60u);
    fputs("At the limit Mika stops recording and transcribes automatically.\n\n"
          "Give a WAV, FLAC or MP3 FILE to transcribe it instead of recording.\n"
          "Files longer than 5 minutes are rejected. Once the model is downloaded,\n"
          "files can be transcribed without an interactive terminal (scripts, cron).\n"
          "Use 'mika -- FILE' for a file name that starts with '-'.\n\n"
          "The first run asks permission to download the fixed " MIKA_MODEL_SIZE_TEXT " English model.\n"
          "Later runs work offline. No account, setup command, or clipboard access.\n"
          "Only the transcript goes to stdout; status messages go to stderr.\n"
          "Example: mika > notes.txt\n\n"
          "Model: " MIKA_MODEL_FILE "\n", stdout);
    fputs("\nTranscripts have punctuation and capitals, which may be wrong.\n"
          "--raw prints plain lowercase words without them.\n"
          "Exit codes: 0 transcript, 1 failure, 2 arguments, 3 no speech, 130 cancelled.\n", stdout);
    char *directory = mika_model_directory();
    if (directory) { printf("Model directory: %s\n", directory); free(directory); }
}

/* 0 to go on, 130 for Esc, Ctrl+C or a signal, 1 for a lost terminal. */
static int stop_requested(MikaTerminal *terminal)
{
    int stop = mika_cancelled() ? 130 : terminal ? mika_terminal_poll_cancel(terminal) : 0;
    if (stop == 1) { mika_error("lost the controlling terminal."); }
    return stop;
}

/* The transcription thread. The main thread keeps the terminal and the microphone,
 * so the timer, Enter and Esc respond while finished parts are transcribed. */
struct Transcription {
    MikaEngine *engine;
    MikaAudio *audio; /* NULL for a file. */
    const float *samples;
    size_t frames;    /* Complete length, set before recorded. */
    char *text;
    int result;       /* Read only after finished or join. */
    MikaAtomic recorded, cancelled, finished;
};

static int transcription_cancelled(void *userdata)
{
    struct Transcription *work = userdata;
    return mika_cancelled() || mika_atomic_get(&work->cancelled);
}

static void transcribe(void *userdata)
{
    struct Transcription *work = userdata;
    int result = 0;
    while (!result && !mika_atomic_get(&work->recorded)) {
        result = transcription_cancelled(work) ? 130 :
                 mika_engine_advance(work->engine, work->samples, mika_audio_frames(work->audio));
        if (!result) { mika_sleep(50); }
    }
    if (!result) { result = mika_engine_finish(work->engine, work->samples, work->frames, &work->text); }
    work->result = result;
    mika_atomic_set(&work->finished, 1);
}

/* Capture is already running. The caller stops it before consuming final PCM. */
static int record_until_finished(struct Transcription *work, MikaTerminal *terminal, int *limit_reached)
{
    double last_audio = mika_now();
    size_t previous_frames = 0;
    unsigned previous_second = UINT32_MAX;
    for (;;) {
        if (mika_cancelled()) { return 130; }
        if (mika_atomic_get(&work->finished)) { return work->result; }
        if (mika_audio_failed(work->audio)) {
            mika_error("microphone capture stopped unexpectedly.");
            return 1;
        }
        size_t frames = mika_audio_frames(work->audio);
        unsigned seconds = (unsigned)(frames / MIKA_SAMPLE_RATE);
        if (seconds != previous_second) {
            char status[96];
            snprintf(status, sizeof(status), "Listening %02u:%02u / %02u:%02u   Enter: finish | Esc: cancel",
                     seconds / 60, seconds % 60, MIKA_MAX_SECONDS / 60u, MIKA_MAX_SECONDS % 60u);
            mika_status_show(status);
            previous_second = seconds;
        }
        if (frames != previous_frames) { last_audio = mika_now(); previous_frames = frames; }
        if (mika_now() - last_audio > 5.0) {
            mika_error("no audio is arriving from the microphone. Check your system input.");
            return 1;
        }
        if (frames >= MIKA_MAX_FRAMES) { *limit_reached = 1; return 0; }
        int key = mika_terminal_key(terminal, 100);
        if (key == '\n') { return 0; }
        if (key == 27 || key == 3) { return 130; }
        if (key == MIKA_KEY_ERROR) {
            mika_error("lost the controlling terminal.");
            return 1;
        }
    }
}

int main(int argc, char **argv)
{
    mika_console_utf8();
    if (argc == 2 && (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0)) {
        help();
        return fflush(stdout) != 0 || ferror(stdout) ? 1 : 0;
    }
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        puts("mika " MIKA_VERSION);
        return fflush(stdout) != 0 || ferror(stdout) ? 1 : 0;
    }
    int raw = 0, options_ended = 0;
    const char *file = NULL;
    for (int i = 1; i < argc; ++i) {
        const char *argument = argv[i];
        if (!options_ended && strcmp(argument, "--") == 0) { options_ended = 1; continue; }
        if (!options_ended && !raw && strcmp(argument, "--raw") == 0) { raw = 1; continue; }
        if (!file && argument[0] && (options_ended || argument[0] != '-')) { file = argument; continue; }
        mika_error("unexpected argument. Run 'mika --help' for usage.");
        return 2;
    }
    if (mika_platform_init() != 0) {
        mika_error("cannot initialize cancellation handling.");
        return 1;
    }
    /* A file needs no terminal: keys only add Esc cancellation and download consent. */
    MikaTerminal *terminal = mika_terminal_open();
    if (!terminal && !file) {
        mika_error("no controlling terminal. Run Mika from an interactive terminal.\n"
                   "      Redirecting stdout (mika > notes.txt) is supported.");
        return 1;
    }
    struct Transcription work = {0};
    MikaThread *thread = NULL;
    float *file_samples = NULL;
    char *model_path = NULL;
    int result = 1;
    int limit_reached = 0;
    if (terminal) { mika_terminal_discard_input(terminal); }
    if (file) {
        /* Reject unreadable files before asking to download or loading the model. */
        mika_status_show("Reading audio file...");
        result = mika_audio_file_load(file, &file_samples, &work.frames);
        if (result) { goto done; }
        work.samples = file_samples;
    }
    mika_status_show("Starting...");
    result = mika_model_ensure(terminal, &model_path);
    if (!result) { result = stop_requested(terminal); }
    if (result) { goto done; }
    mika_status_show("Starting...");
    mika_atomic_init(&work.recorded, file != NULL);
    mika_atomic_init(&work.cancelled, 0);
    mika_atomic_init(&work.finished, 0);
    result = mika_engine_open(model_path, transcription_cancelled, &work, &work.engine);
    if (!result) { result = stop_requested(terminal); }
    if (result) { goto done; }
    if (!file) {
        result = mika_audio_start(&work.audio);
        if (result) { goto done; }
        work.samples = mika_audio_samples(work.audio);
    }
    thread = mika_thread_start(transcribe, &work);
    if (!thread) {
        mika_error("cannot start the transcription thread.");
        result = 1;
        goto done;
    }
    if (!file) {
        result = record_until_finished(&work, terminal, &limit_reached);
        mika_audio_stop(work.audio);
        if (!result && mika_audio_failed(work.audio)) {
            mika_error("microphone capture failed; no transcript produced.");
            result = 1;
        }
        work.frames = mika_audio_frames(work.audio);
    }
    if (!result) {
        char status[80] = "Transcribing...";
        if (limit_reached) {
            snprintf(status, sizeof(status), "Transcribing (%u-minute limit reached)...", MIKA_MAX_SECONDS / 60u);
        }
        mika_status_show(status);
        mika_atomic_set(&work.recorded, 1);
        while (!result && !mika_atomic_get(&work.finished)) {
            result = stop_requested(terminal);
            mika_sleep(10);
        }
    }
    if (result) {
        /* The engine only notices between steps, which can take a second. */
        if (result == 130) { mika_status_show("Cancelling..."); }
        mika_atomic_set(&work.cancelled, 1);
    }
    mika_thread_join(thread);
    if (!result) { result = stop_requested(terminal); }
    if (!result) { result = work.result; }
    if (!result && raw && work.text) { mika_raw_text(work.text); }
done:
    mika_audio_close(work.audio);
    free(file_samples);
    mika_status_clear();
    /* Restore the terminal before publishing output or final diagnostics. */
    mika_terminal_close(terminal);
    free(model_path);
    if (mika_cancelled()) { result = 130; }
    if (result == 130) { fputs("Cancelled.\n", stderr); }
    if (!result && (!work.text || !work.text[strspn(work.text, " \t\r\n\v\f")])) { result = 3; }
    if (result == 3) { fputs("No speech recognized.\n", stderr); }
    if (!result) {
        if (puts(work.text) == EOF || fflush(stdout) != 0) {
            mika_error("cannot write the transcript to stdout.");
            result = 1;
        }
    }
    mika_engine_close(work.engine);
    return result;
}
