#include "audio_file.h"
#include "pcm.h"
#include "platform.h"
#include "miniaudio.h"

#include <stdio.h>
#include <stdlib.h>

/* Resampler rounding can add a few frames to a file of exactly the limit. */
#define MIKA_FILE_SLACK_FRAMES (MIKA_SAMPLE_RATE / 100u)

static int open_decoder(const char *path, const ma_decoder_config *config, ma_decoder *decoder)
{
    ma_result result;
#ifdef _WIN32
    wchar_t *wide = mika_wide_path(path);
    if (!wide) {
        mika_status_clear();
        fputs("mika: the audio file path is not valid UTF-8.\n", stderr);
        return 1;
    }
    result = ma_decoder_init_file_w(wide, config, decoder);
    free(wide);
#else
    result = ma_decoder_init_file(path, config, decoder);
#endif
    if (result == MA_SUCCESS) { return 0; }
    if (result == MA_DOES_NOT_EXIST) {
        mika_status_clear();
        fputs("mika: the audio file does not exist.\n", stderr);
    } else if (result == MA_ACCESS_DENIED) {
        mika_status_clear();
        fputs("mika: permission denied reading the audio file.\n", stderr);
    } else {
        mika_status_clear();
        fprintf(stderr, "mika: cannot read the audio file as WAV, FLAC or MP3: %s.\n",
                ma_result_description(result));
    }
    return 1;
}

int mika_audio_file_load(const char *path, float **samples, size_t *frames)
{
    *samples = NULL;
    *frames = 0;
    ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 1, MIKA_SAMPLE_RATE);
    ma_decoder decoder;
    if (open_decoder(path, &config, &decoder)) { return 1; }
    /* One extra frame beyond the slack distinguishes "at the limit" from "too long". */
    const size_t capacity = (size_t)MIKA_MAX_FRAMES + MIKA_FILE_SLACK_FRAMES + 1u;
    float *buffer = malloc(capacity * sizeof(*buffer));
    if (!buffer) {
        ma_decoder_uninit(&decoder);
        mika_status_clear();
        fputs("mika: not enough memory to read the audio file.\n", stderr);
        return 1;
    }
    size_t total = 0;
    ma_result result = MA_SUCCESS;
    while (total < capacity) {
        if (mika_cancelled(NULL)) { result = MA_CANCELLED; break; }
        ma_uint64 want = capacity - total < MIKA_SAMPLE_RATE ? capacity - total : MIKA_SAMPLE_RATE;
        ma_uint64 read = 0;
        result = ma_decoder_read_pcm_frames(&decoder, buffer + total, want, &read);
        total += (size_t)read;
        if (result != MA_SUCCESS || read == 0) { break; }
    }
    ma_decoder_uninit(&decoder);
    if (result == MA_CANCELLED) { free(buffer); return 130; }
    if (result != MA_SUCCESS && result != MA_AT_END) {
        free(buffer);
        mika_status_clear();
        fprintf(stderr, "mika: cannot decode the audio file: %s.\n", ma_result_description(result));
        return 1;
    }
    if (total == capacity) {
        free(buffer);
        mika_status_clear();
        fprintf(stderr, "mika: the audio file is longer than the %u-minute limit.\n",
                MIKA_MAX_SECONDS / 60u);
        return 1;
    }
    if (total > MIKA_MAX_FRAMES) { total = MIKA_MAX_FRAMES; }
    *samples = buffer;
    *frames = total;
    return 0;
}
