/* STK KIT note maths, free of hardware access so tests/unit can check it. */
#ifndef CHICKEN_KIT_NOTES_H
#define CHICKEN_KIT_NOTES_H

/* Intervals of one stock scale row (12 on/off bytes); returns how many. */
static inline unsigned kit_intervals(const unsigned char *row, unsigned char *iv)
{
    unsigned k, len = 0;

    for (k = 0; k < 12u; k++) {
        if (row[k]) {
            iv[len++] = (unsigned char)k;
        }
    }
    return len;
}

/* Semitones from the sample's note to ROOT, the short way: -5..+6. */
static inline int kit_sample_shift(unsigned root, unsigned src)
{
    unsigned d = (root + 12u - src) % 12u;

    return d > 6u ? (int)d - 12 : (int)d;
}

#endif
