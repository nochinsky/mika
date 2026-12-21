#include "raw_text.h"

#include <stdio.h>
#include <string.h>

int main(void)
{
    static const struct { const char *input, *expected; } cases[] = {
        {"", ""},
        {"  \n", ""},
        {"Test transcript.", "test transcript"},
        {"Hello, world! Is this \"it\"? Yes; (mostly).", "hello world is this it yes mostly"},
        {"Don't use 3.14 at 10:30, use state-of-the-art v0.6.0.", "don't use 3.14 at 10:30 use state-of-the-art v0.6.0"},
        {"It is -5 degrees, 20% off, $5.50, C++, and .NET.", "it is -5 degrees 20% off $5.50 c++ and .net"},
        {"Email Me@Example.com, or see /etc/hosts:", "email me@example.com or see /etc/hosts"},
        {"One - two -- three\xe2\x80\x94""Four \xe2\x80\x94 five.", "one two three four five"},
        {"Pages 10\xe2\x80\x93""20 \xe2\x80\x93 done", "pages 10\xe2\x80\x93""20 done"},
        {"\xe2\x80\x9cIt\xe2\x80\x99s\xe2\x80\x9d \xe2\x80\x98""fine\xe2\x80\x99\xe2\x80\xa6 \xe2\x80\xa6",
         "it\xe2\x80\x99s fine"},
        {"... ?! \"\" ( )", ""},
        {"\xc3\x89""cole Caf\xc3\xa9.", "\xc3\x89""cole caf\xc3\xa9"},
        {" Two  lines\nhere. ", "two lines here"},
        /* A truncated UTF-8 sequence must not be read past its end. */
        {"Bad \xe2\x80", "bad \xe2\x80"},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        char text[256];
        strcpy(text, cases[i].input);
        mika_raw_text(text);
        if (strcmp(text, cases[i].expected) != 0) {
            fprintf(stderr, "FAIL %s: got '%s', expected '%s'\n", cases[i].input, text, cases[i].expected);
            return 1;
        }
        mika_raw_text(text);
        if (strcmp(text, cases[i].expected) != 0) {
            fprintf(stderr, "FAIL not idempotent: '%s'\n", text);
            return 1;
        }
    }
    puts("PASS: raw text keeps words, numbers and symbols, and drops punctuation and capitals");
    return 0;
}
