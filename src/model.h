#ifndef MIKA_MODEL_H
#define MIKA_MODEL_H

#include "platform.h"
#include "verify.h"
#include <stdint.h>

#define MIKA_MODEL_FILE "cohere-transcribe-2.0-nano-Q4_K_M.gguf"
#define MIKA_MODEL_REVISION "e964315c3683c5c767418452ccce0819f455ac11"
#define MIKA_MODEL_SHA256 "96685bb54510d43e6cd7c729d02931a232466721cc4de3cec5d5d4f3438bcf81"
#define MIKA_MODEL_BYTES UINT64_C(334728224)
#define MIKA_MODEL_SIZE_TEXT "335 MB" /* MIKA_MODEL_BYTES in decimal megabytes. */
#define MIKA_MODEL_URL "https://huggingface.co/handy-computer/cohere-transcribe-2.0-nano-gguf/resolve/" MIKA_MODEL_REVISION "/" MIKA_MODEL_FILE
/* Used up to Mika 0.4.0; deleted once its replacement is installed. */
#define MIKA_PREVIOUS_MODEL_FILE "granite-speech-5.0-470m-turboctc-Q4_K_M.gguf"

/* HTTPS only; does not replace destination until the entire payload is verified. */
int mika_model_download(const char *url, const char *destination, uint64_t expected_bytes,
                        const char *expected_sha256, MikaTerminal *terminal);
int mika_model_ensure(MikaTerminal *terminal, char **model_path);

#endif
