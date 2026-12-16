/* Shared stock-3.2.174 addresses for the combined payload.
 * SCALE/KEY/octave: runtime RAM used by the SCALE SETTING UI (session 15).
 * Knob turns change only SCALE_ADDR and KEY_ADDR. The predicted RAM Config
 * bytes at 0xC4B523D4/D8 had zero diffs on knob turns — do not use them. */
#ifndef CHICKEN_SHARED_H
#define CHICKEN_SHARED_H

#define SCALE_ADDR      0xC13CF69Cu
/* Stock scale intervals: 37 rows (stock list order) of 12 on/off bytes from the root. */
#define STOCK_SCALES    ((const unsigned char (*)[12])0xC16BC9B0u)
#define KEY_ADDR        0xC13CF6A0u
#define STOCK_OCT_ADDR  0xC13CF6A4u

#define FILE_OPEN_ADDR  0xC1602B88u
#define FILE_WRITE_ADDR 0xC1602AE0u
#define FILE_CLOSE_ADDR 0xC1602B0Cu
#define FILE_UNLINK_ADDR 0xC1602A7Cu
#define FILE_MKDIR_ADDR 0xC1602B04u

/* MainDelegate slots, words read from the stock image. */
#define SMF_SLOT43_STOCK 0xC15D6B18u
#define SMF_SLOT44_STOCK 0xC15D6A00u
#define SMF_TICK_ADDR    0xC1500CE4u

#endif
