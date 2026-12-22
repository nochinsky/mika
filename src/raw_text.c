#include "raw_text.h"

#include <string.h>

static const char spaces[] = " \t\r\n\v\f";

/* Bytes of an edge mark at the start of text[0..length), or 0. */
static size_t leading_mark(const char *text, size_t length)
{
    static const char *const marks[] = {"\"", "'", "(", "[", "\xe2\x80\x98", "\xe2\x80\x9c", "\xe2\x80\xa6"};
    for (size_t i = 0; i < sizeof(marks) / sizeof(marks[0]); ++i) {
        size_t bytes = strlen(marks[i]);
        if (bytes <= length && memcmp(text, marks[i], bytes) == 0) { return bytes; }
    }
    return 0;
}

/* Bytes of an edge mark at the end of text[0..length), or 0. */
static size_t trailing_mark(const char *text, size_t length)
{
    static const char *const marks[] = {".", ",", "?", "!", ";", ":", "\"", "'", ")", "]", "-",
                                        "\xe2\x80\x93", "\xe2\x80\x99", "\xe2\x80\x9d", "\xe2\x80\xa6"};
    for (size_t i = 0; i < sizeof(marks) / sizeof(marks[0]); ++i) {
        size_t bytes = strlen(marks[i]);
        if (bytes <= length && memcmp(text + length - bytes, marks[i], bytes) == 0) { return bytes; }
    }
    return 0;
}

void mika_raw_text(char *text)
{
    /* An em dash separates words even when written without spaces around it. */
    for (char *dash = strstr(text, "\xe2\x80\x94"); dash; dash = strstr(dash, "\xe2\x80\x94")) {
        memset(dash, ' ', 3);
    }
    const char *input = text + strspn(text, spaces);
    char *output = text;
    while (*input) {
        size_t length = strcspn(input, spaces);
        const char *next = input + length;
        next += strspn(next, spaces);
        const char *word = input;
        size_t mark;
        while ((mark = trailing_mark(word, length)) != 0) { length -= mark; }
        while ((mark = leading_mark(word, length)) != 0) { word += mark; length -= mark; }
        if (length) {
            if (output != text) { *output++ = ' '; }
            for (size_t i = 0; i < length; ++i) {
                char value = word[i];
                *output++ = value >= 'A' && value <= 'Z' ? (char)(value - 'A' + 'a') : value;
            }
        }
        input = next;
    }
    *output = '\0';
}
