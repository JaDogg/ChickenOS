/* ENGINE/VECTOR synth preset files on SD (CHKE/CHKV format). */
#ifndef PRESET_FILE_H
#define PRESET_FILE_H

#include "macro_synth.h"

/* Synth presets on the card, two kinds x 16 slots:
 *   ENGINE  SmplTrek/Preset/ENG_NN.PRS  the edit-buffer voice (params 0..63),
 *           no vector params, plus an 8-char name.
 *   VECTOR  SmplTrek/Preset/VEC_NN.PRS  a preset name, 4 corner voices + vector
 *           settings (params 65..78: corner preset picks, X/Y, mode, render, X/Y LFOs) and
 *           the 4 corner names as shown (custom name, else the preset label).
 * Param order is MS_PARAM order; counts are stored so the config can grow.
 * ENGINE: "CHKE" ver cnt name[8] params[cnt]
 * VECTOR: "CHKV" ver cnt edit vcnt preset[8] names[4][8] vparams[vcnt] corners[4][cnt] */
#define PF_SLOTS 16u
#define PF_VERSION 1u
#define PF_VEC_VERSION 2u
#define PF_NAME 8u
#define PF_CORNERS 4u
#define PF_PICKS 26u /* corner knob: 10 built-in voices, then the 16 card ENGINE slots */
#define PF_ENG_PARAMS 70u                          /* params 0..69 = voice (incl. OCT, OSC2 engine) */
#define PF_VEC_PARAMS (MS_PARAM_COUNT - PF_ENG_PARAMS)
#define PF_ENG_HDR 6u
#define PF_ENG_MAX (PF_ENG_HDR + PF_NAME + PF_ENG_PARAMS)
#define PF_VEC_HDR 8u
#define PF_VEC_MAX (PF_VEC_HDR + 5u * PF_NAME + PF_VEC_PARAMS + 4u * PF_ENG_PARAMS)

enum { PF_ENGINE = 0, PF_VECTOR = 1 };
enum { PF_OK = 0, PF_ERR_OPEN, PF_ERR_IO, PF_ERR_FORMAT, PF_ERR_EMPTY };

extern u16 pf_used;                      /* bit n = slot n has a file (set by pf_scan) */
extern char pf_slot_name[PF_SLOTS][9];   /* name read from each used slot (set by pf_scan) */
extern char pf_status[24];
extern u8 pf_corner_name[PF_CORNERS][PF_NAME + 1u];          /* live corner names, '_' = blank */

extern u8 pf_preset_name[9];             /* vector preset name written by encode */
void pf_names_init(void);                /* default "CORNER_A".."CORNER_D" (once) */
void pf_scan(u8 kind);
int pf_save(u8 kind, u8 slot);           /* ENGINE: the edit corner; VECTOR: all four */
int pf_load(u8 kind, u8 slot);

int pf_delete(u8 kind, u8 slot);
int pf_rename(u8 kind, u8 slot, const u8 *name); /* rewrites the stored 8-char name */
int pf_save_first_free(u8 kind);         /* needs a current pf_scan(kind) */
void pf_load_factory(u8 which);          /* built-in voice into the edit corner */
/* VECTOR corner knob: load the next preset up or down into corner j only */
void pf_corner_pick(u8 j, int step);
void pf_names_reset(void);
void pf_set_status(const char *s);

/* Pure-ish helpers (no card access). */
u32 pf_encode_engine(const ms_config_t *c, const u8 *name, u8 *out);   /* returns size */
int pf_decode_engine(const u8 *buf, u32 n, ms_config_t *c, u8 *name9); /* patches voice params only */
u32 pf_encode_vector(u8 *out);           /* from live state, returns size */
int pf_decode_vector(const u8 *buf, u32 n); /* validates, then applies to live state */
void pf_path(u8 kind, u8 slot, char *out);  /* >= 28 bytes */

#endif
