/* Real miniaudio decoding of generated files. No microphone, model or network. */
#include "audio_file.h"
#include "pcm.h"
#include "platform.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (0)

static char *directory;

static char *path_for(const char *name)
{
    char *path = mika_path_join(directory, name);
    if (!path) { fputs("out of memory\n", stderr); exit(1); }
    return path;
}

static void put16(FILE *file, unsigned value)
{
    unsigned char bytes[2] = {(unsigned char)(value & 0xffu), (unsigned char)((value >> 8) & 0xffu)};
    fwrite(bytes, 1, 2, file);
}

static void put32(FILE *file, uint32_t value)
{
    unsigned char bytes[4] = {(unsigned char)(value & 0xffu), (unsigned char)((value >> 8) & 0xffu),
                              (unsigned char)((value >> 16) & 0xffu), (unsigned char)((value >> 24) & 0xffu)};
    fwrite(bytes, 1, 4, file);
}

/* 16-bit PCM WAV with a sine (amplitude 0.5) on every channel. */
static char *write_wav(const char *name, unsigned rate, unsigned channels, double seconds)
{
    char *path = path_for(name);
    FILE *file = mika_fopen(path, "wb");
    if (!file) { fprintf(stderr, "cannot create %s\n", path); exit(1); }
    uint32_t frames = (uint32_t)llround(seconds * rate);
    uint32_t data = frames * channels * 2u;
    fwrite("RIFF", 1, 4, file); put32(file, 36u + data); fwrite("WAVEfmt ", 1, 8, file);
    put32(file, 16); put16(file, 1); put16(file, channels); put32(file, rate);
    put32(file, rate * channels * 2u); put16(file, channels * 2u); put16(file, 16);
    fwrite("data", 1, 4, file); put32(file, data);
    for (uint32_t i = 0; i < frames; ++i) {
        double value = 0.5 * sin(2.0 * 3.14159265358979 * 440.0 * (double)i / rate);
        int sample = (int)lround(value * 32767.0);
        for (unsigned c = 0; c < channels; ++c) { put16(file, (unsigned)(sample & 0xffff)); }
    }
    if (fclose(file) != 0) { fprintf(stderr, "cannot write %s\n", path); exit(1); }
    return path;
}

static char *write_bytes(const char *name, const char *bytes, size_t length)
{
    char *path = path_for(name);
    FILE *file = mika_fopen(path, "wb");
    if (!file || fwrite(bytes, 1, length, file) != length || fclose(file) != 0) {
        fprintf(stderr, "cannot write %s\n", path);
        exit(1);
    }
    return path;
}

static void expect_audio(const char *path, size_t min_frames, size_t max_frames)
{
    float *samples = NULL;
    size_t frames = 0;
    CHECK(mika_audio_file_load(path, &samples, &frames) == 0);
    CHECK(samples != NULL);
    CHECK(frames >= min_frames && frames <= max_frames);
    if (samples && frames > 1600) {
        /* Skip resampler warm-up at both ends; a 0.5 sine has RMS ~0.354. */
        double sum = 0.0;
        size_t count = 0;
        for (size_t i = 800; i < frames - 800; ++i) { sum += (double)samples[i] * samples[i]; ++count; }
        double rms = sqrt(sum / (double)count);
        CHECK(rms > 0.32 && rms < 0.39);
    }
    free(samples);
}

static void expect_failure(const char *path)
{
    static float sentinel;
    float *samples = &sentinel;
    size_t frames = 99;
    CHECK(mika_audio_file_load(path, &samples, &frames) == 1);
    CHECK(samples == NULL);
    CHECK(frames == 0);
}

int main(int argc, char **argv)
{
    if (argc != 2) { fputs("usage: mika-audio-file-unit SCRATCH_DIRECTORY\n", stderr); return 2; }
    directory = argv[1];
    if (mika_mkdirs(directory) != 0) { fprintf(stderr, "cannot create %s\n", directory); return 1; }
    char *path;

    /* Resampled and downmixed to 16 kHz mono. */
    path = write_wav("stereo-44k.wav", 44100, 2, 1.0); expect_audio(path, 15950, 16050); free(path);
    path = write_wav("mono-48k.wav", 48000, 1, 1.0); expect_audio(path, 15950, 16050); free(path);
    path = write_wav("mono-16k.wav", 16000, 1, 2.5); expect_audio(path, 39950, 40050); free(path);
    /* UTF-8 path, which needs the wide API on Windows. */
    path = write_wav("voz-\xc3\xb1" "a.wav", 16000, 1, 1.0); expect_audio(path, 15950, 16050); free(path);

    /* Exactly the limit is accepted; anything clearly longer is rejected, not truncated. */
    path = write_wav("limit.wav", 8000, 1, MIKA_MAX_SECONDS);
    expect_audio(path, MIKA_MAX_FRAMES - 64, MIKA_MAX_FRAMES);
    free(path);
    path = write_wav("too-long.wav", 8000, 1, MIKA_MAX_SECONDS + 1.0); expect_failure(path); free(path);

    /* Zero-length data decodes to no frames; the engine then rejects it. */
    {
        float *samples = NULL;
        size_t frames = 99;
        path = write_wav("empty.wav", 16000, 1, 0.0);
        int result = mika_audio_file_load(path, &samples, &frames);
        CHECK(result == 1 || (result == 0 && frames == 0));
        free(samples);
        free(path);
    }

    path = write_bytes("text.wav", "this is not audio at all\n", 25); expect_failure(path); free(path);
    path = write_bytes("zero.mp3", "", 0); expect_failure(path); free(path);
    path = path_for("missing.wav"); expect_failure(path); free(path);

    if (failures) { fprintf(stderr, "%d audio file check(s) failed\n", failures); return 1; }
    puts("audio file decoding: ok");
    return 0;
}
