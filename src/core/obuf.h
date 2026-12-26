/* Size of obuf, the one staging buffer for file I/O (defined in synth_voice.c). */
#ifndef CHICKEN_OBUF_H
#define CHICKEN_OBUF_H

#define OBUF_SAMPLES       4096u                /* int16 */
#define OBUF_BYTES         (OBUF_SAMPLES * 2u)
#define OBUF_STEREO_FRAMES (OBUF_SAMPLES / 2u)

#endif
