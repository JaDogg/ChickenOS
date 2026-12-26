// OLED layout constants (picture area, lists, knob rows).
#ifndef UI_LAYOUT_H
#define UI_LAYOUT_H

#define UI_COL_X(c) ((c) * 32)
#define UI_COL_W 32
#define UI_GRAPH_Y0 14
#define UI_GRAPH_Y1 74
#define UI_LABEL_Y 78
#define UI_VALUE_Y 88
#define UI_BAR_Y 101
#define UI_IND_Y 108
#define UI_CTX_Y 98
#define UI_FN_Y 117

#define UI_PIC_Y0 16
#define UI_PIC_Y1 74
#define UI_PIC_MID 45
#define UI_PIC_CLAMP_LO 17
#define UI_PIC_CLAMP_HI 73
#define UI_PIC_BAR_H 48
#define UI_PIC_BAR_LABEL_Y 65

#define UI_LIST_MARGIN_X 2
#define UI_LIST_INNER_W 124
#define UI_LIST_FIRST_Y 14
#define UI_LIST_ROW_H 10
#define UI_LIST_ROW_H11 11
#define UI_LIST_ROW_STEP 10
#define UI_LIST_ROW_STEP11 11
#define UI_LIST_ROW_STEP12 12

#define UI_MENU_FIRST_Y 14
#define UI_MENU_DIVIDER_Y 93 /* rule above the two description lines */
/* menu rows that fit above the divider */
#define UI_MENU_ROWS ((unsigned)((UI_MENU_DIVIDER_Y - UI_MENU_FIRST_Y) / UI_LIST_ROW_STEP11))
#define UI_KITCFG_FIRST_Y 13
#define UI_BOUNCE_ROWS_Y0 30
#define UI_PICK_FIRST_Y 14
#define UI_CORNER_FIRST_Y 16

#define UI_MARGIN_L 4
#define UI_MARGIN_BODY 6

#endif