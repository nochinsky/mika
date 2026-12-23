#include "model.h"
#include "mika_version.h"

#include <curl/curl.h>
#include <openssl/evp.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

struct Download {
    FILE *file;
    EVP_MD_CTX *hash;
    MikaTerminal *terminal;
    uint64_t bytes, limit;
    int stop_result; /* 0 running, 1 terminal failure, 130 cancellation. */
    int last_percent;
    int show_progress;
};

static size_t download_write(char *data, size_t size, size_t count, void *userdata)
{
    struct Download *download = userdata;
    if (size && count > SIZE_MAX / size) { return 0; }
    size_t bytes = size * count;
    if (mika_cancelled() || (uint64_t)bytes > download->limit - download->bytes) { return 0; }
    size_t written = fwrite(data, 1, bytes, download->file);
    download->bytes += (uint64_t)written;
    if (EVP_DigestUpdate(download->hash, data, written) != 1) { return 0; }
    return written;
}

static int download_progress(void *userdata, curl_off_t total, curl_off_t current,
                              curl_off_t upload_total, curl_off_t uploaded)
{
    (void)total; (void)current; (void)upload_total; (void)uploaded;
    struct Download *download = userdata;
    if (download->terminal && !download->stop_result) {
        download->stop_result = mika_terminal_poll_cancel(download->terminal);
    }
    if (mika_cancelled() || download->stop_result) { return 1; }
    int percent = download->limit ? (int)(100.0 * (double)download->bytes / (double)download->limit) : 0;
    if (download->show_progress && percent != download->last_percent) {
        fprintf(stderr, "\r  Downloading model: %3d%%", percent);
        fflush(stderr);
        download->last_percent = percent;
    }
    return 0;
}

static const char *certificate_bundle(void)
{
    /* Standard curl CLI convention, useful behind a privately trusted proxy. */
    const char *bundle = getenv("CURL_CA_BUNDLE");
    if (bundle && bundle[0]) { return bundle; }
#ifndef _WIN32
    /* Static release dependencies must use the HOST trust store, not a
     * build runner's vcpkg prefix. These cover Arch, Debian/Ubuntu and Fedora. */
    static const char *const paths[] = {"/etc/ssl/certs/ca-certificates.crt", "/etc/ssl/cert.pem",
                                        "/etc/pki/tls/certs/ca-bundle.crt"};
    for (size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); ++i) {
        FILE *certificates = fopen(paths[i], "rb");
        if (certificates) { fclose(certificates); return paths[i]; }
    }
#endif
    return NULL;
}

static CURLcode configure_transfer(CURL *curl, const char *url, char *error, struct Download *download)
{
    CURLcode status = CURLE_OK;
#define SET_OPTION(option, value) do { \
    status = curl_easy_setopt(curl, option, value); \
    if (status != CURLE_OK) { return status; } \
} while (0)
    SET_OPTION(CURLOPT_URL, url);
    SET_OPTION(CURLOPT_ERRORBUFFER, error);
    SET_OPTION(CURLOPT_PROTOCOLS_STR, "https");
    SET_OPTION(CURLOPT_REDIR_PROTOCOLS_STR, "https");
    SET_OPTION(CURLOPT_FOLLOWLOCATION, 1L);
    SET_OPTION(CURLOPT_MAXREDIRS, 5L);
    SET_OPTION(CURLOPT_FAILONERROR, 1L);
    SET_OPTION(CURLOPT_SSL_VERIFYPEER, 1L);
    SET_OPTION(CURLOPT_SSL_VERIFYHOST, 2L);
    const char *certificates = certificate_bundle();
    if (certificates) { SET_OPTION(CURLOPT_CAINFO, certificates); }
    SET_OPTION(CURLOPT_CONNECTTIMEOUT, 30L);
    SET_OPTION(CURLOPT_LOW_SPEED_LIMIT, 1024L);
    SET_OPTION(CURLOPT_LOW_SPEED_TIME, 30L);
    SET_OPTION(CURLOPT_TIMEOUT, 3600L);
    SET_OPTION(CURLOPT_NOSIGNAL, 1L);
    SET_OPTION(CURLOPT_MAXFILESIZE_LARGE, (curl_off_t)download->limit);
    SET_OPTION(CURLOPT_USERAGENT, "mika/" MIKA_VERSION);
    SET_OPTION(CURLOPT_WRITEFUNCTION, download_write);
    SET_OPTION(CURLOPT_WRITEDATA, download);
    SET_OPTION(CURLOPT_NOPROGRESS, 0L);
    SET_OPTION(CURLOPT_XFERINFOFUNCTION, download_progress);
    SET_OPTION(CURLOPT_XFERINFODATA, download);
#undef SET_OPTION
    return status;
}

static int transfer(CURL *curl, const char *url, struct Download *download)
{
    char error[CURL_ERROR_SIZE] = {0};
    CURLcode status = configure_transfer(curl, url, error, download);
    if (status != CURLE_OK) {
        mika_error("cannot configure HTTPS download: %s.", curl_easy_strerror(status));
        return 1;
    }
    status = curl_easy_perform(curl);
    if (download->show_progress) { fputc('\n', stderr); }
    if (mika_cancelled() || download->stop_result == 130) { return 130; }
    if (download->stop_result) {
        mika_error("lost the controlling terminal; download discarded.");
        return 1;
    }
    long response = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response);
    if (status != CURLE_OK || response != 200) {
        mika_error("download failed: %s (HTTP %ld).", error[0] ? error : curl_easy_strerror(status), response);
        return 1;
    }
    return 0;
}

static int verify_download(struct Download *download, const char *expected_sha256)
{
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned digest_bytes = 0;
    char hex[65];
    if (EVP_DigestFinal_ex(download->hash, digest, &digest_bytes) != 1 || digest_bytes != 32) {
        mika_error("cannot finish the model checksum.");
        return 1;
    }
    mika_sha256_hex(digest, hex);
    if (download->bytes != download->limit || strcmp(hex, expected_sha256) != 0) {
        mika_error("model size or SHA-256 mismatch; download discarded.");
        return 1;
    }
    return 0;
}

/* Closes the file. The destination only ever holds a complete, verified model. */
static int publish_download(struct Download *download, const char *temporary, const char *destination)
{
    int flushed = mika_flush_file(download->file);
    int closed = fclose(download->file);
    download->file = NULL;
    if (flushed != 0 || closed != 0) {
        mika_error("cannot write the downloaded model to disk.");
        return 1;
    }
    if (mika_cancelled()) { return 130; }
    if (mika_replace_file(temporary, destination) != 0) {
        mika_error("cannot publish the verified model in its data directory.");
        return 1;
    }
    return 0;
}

int mika_model_download(const char *url, const char *destination, uint64_t expected_bytes,
                        const char *expected_sha256, MikaTerminal *terminal)
{
    if (mika_cancelled()) { return 130; }
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
        mika_error("cannot initialize HTTPS downloads.");
        return 1;
    }
    int result = 1;
    char *temporary = NULL;
    CURL *curl = curl_easy_init();
    struct Download download = {
        .file = mika_temp_file(destination, &temporary), .hash = EVP_MD_CTX_new(), .terminal = terminal,
        .limit = expected_bytes, .last_percent = -1, .show_progress = mika_stderr_is_terminal(),
    };
    if (!curl || !download.hash || !download.file ||
        EVP_DigestInit_ex(download.hash, EVP_sha256(), NULL) != 1) {
        mika_error("cannot create a private model download file.");
    } else {
        result = transfer(curl, url, &download);
        if (!result) { result = verify_download(&download, expected_sha256); }
        if (!result) { result = publish_download(&download, temporary, destination); }
    }
    if (download.file) { fclose(download.file); }
    if (temporary) { mika_remove_file(temporary); }
    free(temporary);
    EVP_MD_CTX_free(download.hash);
    curl_easy_cleanup(curl);
    curl_global_cleanup();
    return result;
}

/* The replaced model is useless to this version and nearly as large as the new one. */
static int previous_model_exists(const char *path)
{
    FILE *file = path ? mika_fopen(path, "rb") : NULL;
    if (file) { fclose(file); }
    return file != NULL;
}

/* Consent is only ever read from a terminal, never from stdin or a script. */
static int ask_to_download(MikaTerminal *terminal, const char *path, int replaces_previous)
{
    if (!terminal) {
        mika_error("the speech model is missing or incomplete. Run 'mika' once in an\n"
                   "      interactive terminal to download it, then retry.");
        return 1;
    }
    fprintf(stderr, "  Mika needs its English speech model (" MIKA_MODEL_SIZE_TEXT ").\n"
                    "  Location: %s\n"
                    "  Installation/replacement happens only after verification.\n", path);
    if (replaces_previous) {
        fputs("  It replaces the model of an older Mika version, which is then deleted.\n", stderr);
    }
    fputs("  Download now? [y/N] ", stderr);
    fflush(stderr);
    int key;
    do {
        if (mika_cancelled()) { return 130; }
        key = mika_terminal_key(terminal, 100);
    } while (key == MIKA_KEY_TIMEOUT);
    if (key == MIKA_KEY_ERROR) {
        fputc('\n', stderr);
        mika_error("lost the controlling terminal.");
        return 1;
    }
    const int accepted = key == 'y' || key == 'Y';
    fputs(accepted ? "yes\n" : "no\n", stderr);
    return accepted ? 0 : 130;
}

/* Called with the directory locked. */
static int install_model(MikaTerminal *terminal, const char *path, const char *previous)
{
    /* Another process may have completed installation while we asked for consent. */
    int valid = mika_model_verify(path, MIKA_MODEL_BYTES, MIKA_MODEL_SHA256);
    if (valid == 130) { return 130; }
    if (valid == MIKA_MODEL_VALID) { return 0; }
    fputs("  Downloading and verifying model; Ctrl+C or Esc cancels.\n", stderr);
    int result = mika_model_download(MIKA_MODEL_URL, path, MIKA_MODEL_BYTES, MIKA_MODEL_SHA256, terminal);
    if (result) { return result; }
    if (previous_model_exists(previous) && mika_remove_file(previous) != 0) {
        mika_error("cannot delete the older model: %s", previous);
    }
    fputs("  Model ready.\n", stderr);
    return 0;
}

int mika_model_ensure(MikaTerminal *terminal, char **model_path)
{
    *model_path = NULL;
    int result = 1;
    char *directory = mika_model_directory();
    char *path = directory ? mika_path_join(directory, MIKA_MODEL_FILE) : NULL;
    char *previous = directory ? mika_path_join(directory, MIKA_PREVIOUS_MODEL_FILE) : NULL;
    MikaFileLock *lock = NULL;
    if (!path) {
        mika_error("cannot resolve a writable per-user model directory.");
        goto done;
    }
    int valid = mika_model_verify(path, MIKA_MODEL_BYTES, MIKA_MODEL_SHA256);
    if (valid == 130) { result = 130; goto done; }
    if (valid == MIKA_MODEL_VALID) { result = 0; goto done; }
    mika_status_clear();
    if (valid == MIKA_MODEL_IO_ERROR) {
        mika_error("cannot read model at %s. Check file permissions.", path);
        goto done;
    }
    result = ask_to_download(terminal, path, previous_model_exists(previous));
    if (result) { goto done; }
    result = 1;
    if (mika_mkdirs(directory) != 0) {
        mika_error("cannot create model directory: %s.", directory);
        goto done;
    }
    lock = mika_lock_acquire(directory);
    if (!lock) {
        mika_error("cannot lock the model directory; another Mika may be preparing it. Try again.");
        goto done;
    }
    result = install_model(terminal, path, previous);
done:
    mika_lock_release(lock);
    free(directory);
    free(previous);
    if (!result) { *model_path = path; } else { free(path); }
    return result;
}
