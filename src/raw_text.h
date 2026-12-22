#ifndef MIKA_RAW_TEXT_H
#define MIKA_RAW_TEXT_H

/* --raw: the speech model always writes punctuation and capitals, so remove
 * them in place from UTF-8 text. Only marks at word edges go; characters inside
 * a word (don't, 3.14, 10:30, state-of-the-art), signs and symbols (-5, $5,
 * 20%) stay. Letters outside ASCII keep their case. Words are joined by single
 * spaces; text that held only punctuation becomes empty. Never grows. */
void mika_raw_text(char *text);

#endif
