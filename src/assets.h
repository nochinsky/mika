#ifndef MIKA_ASSETS_H
#define MIKA_ASSETS_H

/* UTF-8 path of a file shipped beside the real executable, never relative to the
 * working directory. The name is a compile-time constant. Caller frees; NULL on failure. */
char *mika_asset_path(const char *name);

#endif
