/* File browser: list one folder of the card (folders first, then files of one extension),
 * enter folders, go up to a top folder. Used by the STK WAV picker and SMF UTIL. */
#ifndef FILE_BROWSE_H
#define FILE_BROWSE_H

#include "core/types.h"

#define FB_MAX 40u
#define FB_NAME 48u     /* longer names are not listed */
#define FB_PATH 128u

typedef struct {
    char ent[FB_MAX][FB_NAME];  /* folder names end in '/' */
    char cwd[FB_PATH];
    char path[FB_PATH];         /* full path of the file fb_enter() last chose */
    const char *top;            /* fb_back() stops here */
    const char *ext;            /* wanted extension, upper case, e.g. ".WAV" */
    const char *status;         /* "" when fine */
    u32 count, cursor, magic;
} FileBrowse;

/* First call starts in `start` (inside `top`); later calls keep the folder. Then lists it. */
void fb_open(FileBrowse *b, const char *top, const char *start, const char *ext);
void fb_move(FileBrowse *b, int d);
/* OK on the cursor row: a folder is entered (returns 0), a file sets b->path (returns 1). */
int fb_enter(FileBrowse *b);
int fb_back(FileBrowse *b);     /* 1 = went up a folder, 0 = already at the top */

#endif
