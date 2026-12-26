/* Eight-character name editor buffer helpers. */
#ifndef NAME_EDIT_H
#define NAME_EDIT_H

#include "core/types.h"

#define NE_NAME_LEN 8u /* characters; buffers hold one more for the NUL */

void ne_set_cstr(const char *s, u8 *buf, u8 *cur);
void ne_load_pad(u8 *buf, u8 *cur, const u8 *src);
u8 ne_up_ch(u8 c);

/* is_filename: refuse chars FAT cannot hold (" * + , . / : ; < = > ? [ \ ] |) */
void name_edit_bind(u8 *buf, u8 *cur, u8 is_filename); /* current editor buffer */
void name_draw(void *canvas);
void name_key(u32 bit);
void name_knob(int encoder, int delta);
void edit_name(u8 owner, const u8 *src, u8 is_filename);

#endif