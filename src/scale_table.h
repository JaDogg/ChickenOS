/* scale_table.h — the 37-scale interval table for STK KIT pad notes.
 *
 * Index order MUST match the stock firmware's scale list (read live from the
 * pointer table 0xC16FC073, emulator sessions 11-15, 3 Dec 2026):
 *   0 CHROMATIC, 1 MAJOR (IONIAN), 2 MINOR (AEOLIAN), 3 HARMONIC MINOR,
 *   4 MELODIC MINOR, 5 DORIAN, 6 PHRYGIAN, 7 LYDIAN, 8 MIXOLYDIAN,
 *   9 LOCRIAN, 10 SUPER LOCRIAN, 11 MAJOR BLUES, 12 MINOR BLUES,
 *   13 DIMINISHED, 14 COM DIM, 15 MAJOR PENTATONIC, 16 MINOR PENTATONIC,
 *   17 RAGA1 (BHAIRAV), 18 RAGA2, 19 RAGA3, 20 ARABIC, 21 SPANISH,
 *   22 GYPSY, 23 MINOR GYPSY, 24 EGYPTIAN, 25 HAWAIIAN, 26 PELOG,
 *   27 HIRAJOSHI, 28 IN-SEN, 29 IWATO, 30 KUMOI, 31 MIYAKO BUSHI,
 *   32 RYUKYU, 33 CHINESE, 34 WHOLE TONE, 35 WHOLE HALF, 36 5TH INTERVAL.
 *
 * Provenance per scale (see the per-entry comment):
 *   STRATA  — Devko/STRATA core/scale.* (MIT,
 *             https://github.com/Devko/STRATA, core/scale.*). The 15 STRATA scales.
 *   LIVE    — empirically verified on the stock firmware: scale[4]
 *             MELODIC MINOR {0,2,3,5,7,9,11} from root C# (61), session 13
 *             full 15-pad layout capture.
 *   THEORY  — standard music-theory intervals for the scale name. The
 *             stock firmware has no interval table to read (dig-10 §5.3:
 *             no scale-index -> data-table indexing anywhere), so these
 *             are the textbook pitch sets for the name. Flagged entries
 *             are genuinely ambiguous (two names for one scale, or a name
 *             with several traditional forms); they are the best
 *             textbook reading and are marked for the empirical sweep
 *             (set each scale 0-36 on the SCALE screen, capture the
 *             15-pad layout, derive the intervals from the pitch classes).
 *   UNKNOWN — no reliable textbook reading for the name (RAGA2, RAGA3,
 *             HAWAIIAN). Falls back to chromatic, so every pad still
 *             plays a note. Flagged for the empirical sweep.
 *
 * Attribution: the 15 STRATA intervals are taken from STRATA's
 * core/scale.hpp (MIT, Copyright Devko/STRATA contributors);
 * upstream: https://github.com/Devko/STRATA
 */

typedef struct {
    unsigned char len;      /* number of notes in one octave (2..12) */
    unsigned char iv[12];   /* semitone offsets from the root, ascending */
} scale_def_t;

static const scale_def_t SCALE_TABLE[37] = {
    /*  0 CHROMATIC */          {12, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}}, /* STRATA */
    /*  1 MAJOR (IONIAN) */     {7,  {0, 2, 4, 5, 7, 9, 11}},                  /* STRATA */
    /*  2 MINOR (AEOLIAN) */    {7,  {0, 2, 3, 5, 7, 8, 10}},                  /* STRATA */
    /*  3 HARMONIC MINOR */     {7,  {0, 2, 3, 5, 7, 8, 11}},                  /* STRATA */
    /*  4 MELODIC MINOR */      {7,  {0, 2, 3, 5, 7, 9, 11}},                  /* STRATA + LIVE */
    /*  5 DORIAN */             {7,  {0, 2, 3, 5, 7, 9, 10}},                  /* STRATA */
    /*  6 PHRYGIAN */           {7,  {0, 1, 3, 5, 7, 8, 10}},                  /* STRATA */
    /*  7 LYDIAN */             {7,  {0, 2, 4, 6, 7, 9, 11}},                  /* STRATA */
    /*  8 MIXOLYDIAN */         {7,  {0, 2, 4, 5, 7, 9, 10}},                  /* STRATA */
    /*  9 LOCRIAN */            {7,  {0, 1, 3, 5, 6, 8, 10}},                  /* STRATA */
    /* 10 SUPER LOCRIAN */      {7,  {0, 1, 3, 4, 6, 8, 10}},                  /* THEORY: altered */
    /* 11 MAJOR BLUES */        {6,  {0, 2, 3, 4, 7, 9}},                      /* THEORY */
    /* 12 MINOR BLUES */        {6,  {0, 3, 5, 6, 7, 10}},                     /* STRATA blues */
    /* 13 DIMINISHED */         {8,  {0, 2, 3, 5, 6, 8, 9, 11}},               /* STRATA whole-half */
    /* 14 COM DIM */            {8,  {0, 1, 3, 4, 6, 7, 9, 10}},               /* THEORY: half-whole octatonic; name ambiguous, flagged */
    /* 15 MAJOR PENTATONIC */   {5,  {0, 2, 4, 7, 9}},                         /* STRATA */
    /* 16 MINOR PENTATONIC */   {5,  {0, 3, 5, 7, 10}},                        /* STRATA */
    /* 17 RAGA1 (BHAIRAV) */    {7,  {0, 1, 4, 5, 7, 8, 11}},                  /* THEORY: Bhairav */
    /* 18 RAGA2 */              {12, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}}, /* UNKNOWN -> chromatic */
    /* 19 RAGA3 */              {12, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}}, /* UNKNOWN -> chromatic */
    /* 20 ARABIC */             {7,  {0, 1, 4, 5, 7, 8, 11}},                  /* THEORY: double harmonic major */
    /* 21 SPANISH */            {7,  {0, 1, 4, 5, 7, 8, 10}},                  /* THEORY: Phrygian dominant */
    /* 22 GYPSY */              {7,  {0, 1, 4, 5, 7, 8, 10}},                  /* THEORY: same pitch set as SPANISH; split ambiguous, flagged */
    /* 23 MINOR GYPSY */        {7,  {0, 2, 3, 6, 7, 8, 11}},                  /* THEORY: Hungarian minor */
    /* 24 EGYPTIAN */           {5,  {0, 2, 5, 7, 10}},                        /* THEORY */
    /* 25 HAWAIIAN */           {12, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}}, /* UNKNOWN -> chromatic */
    /* 26 PELOG */              {7,  {0, 1, 3, 5, 7, 8, 10}},                  /* THEORY: common 7-note form; pelog has variants, flagged */
    /* 27 HIRAJOSHI */          {5,  {0, 2, 3, 7, 8}},                         /* THEORY */
    /* 28 IN-SEN */             {5,  {0, 1, 5, 7, 8}},                         /* THEORY */
    /* 29 IWATO */              {5,  {0, 1, 5, 6, 10}},                        /* THEORY */
    /* 30 KUMOI */              {5,  {0, 2, 3, 7, 9}},                         /* THEORY */
    /* 31 MIYAKO BUSHI */       {5,  {0, 1, 5, 7, 8}},                         /* THEORY: same pitch set as IN-SEN */
    /* 32 RYUKYU */             {5,  {0, 4, 5, 7, 11}},                        /* THEORY */
    /* 33 CHINESE */            {5,  {0, 2, 4, 7, 9}},                         /* THEORY: same pitch set as MAJOR PENTATONIC */
    /* 34 WHOLE TONE */         {6,  {0, 2, 4, 6, 8, 10}},                     /* STRATA */
    /* 35 WHOLE HALF */         {8,  {0, 2, 3, 5, 6, 8, 9, 11}},               /* THEORY: whole-half octatonic, same as DIMINISHED */
    /* 36 5TH INTERVAL */       {2,  {0, 7}},                                  /* THEORY */
};
