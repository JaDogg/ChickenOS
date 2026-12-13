#ifndef CHICKEN_SMF_H
#define CHICKEN_SMF_H

#ifndef CHICKEN_HAVE_U8
typedef unsigned int u32;
typedef unsigned char u8;
#define CHICKEN_HAVE_U8
#endif

void smf_init(void);
extern u8 smf_name_base[9];
extern u8 smf_name_cursor;
extern char smf_status[24];

extern u32 smf_src_kind, smf_src_seq, smf_src_notes;
void smf_pick_init(void);
void smf_pick_move(int dkind, int dseq);

void smf_name_default(void);
void smf_name_left(void);
void smf_name_right(void);
void smf_name_up(void);
void smf_name_down(void);
/* 0 = wrote, 1 = overwrite ask, 2 = error / empty. */
int smf_commit(void);
u32 smf_file_exists(const char *path);
void smf_overwrite_yes(void);
void smf_overwrite_no(void);

#endif
