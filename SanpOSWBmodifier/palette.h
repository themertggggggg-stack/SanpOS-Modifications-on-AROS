/* the tint colours offered by the top bar, Launcher and sidebar settings */
#ifndef SANP_PALETTE_H
#define SANP_PALETTE_H
#define PAL_N 25
static const char *PalNames[] = { "White", "Black", "Graphite", "Silver", "Red", "Crimson", "Orange", "Amber", "Yellow", "Lime", "Green", "Forest", "Mint",
                                  "Teal", "Cyan", "Sky", "Blue", "Navy", "Indigo", "Purple", "Magenta", "Pink", "Rose", "Brown", "Sand", "Custom", NULL };
static const ULONG PalHex[] = { 0xFFFFFF, 0x000000, 0x68707F, 0xB8BEC8, 0xE5383B, 0x9B1D3A, 0xFF8A12, 0xFFB000, 0xF4D03F, 0x8BC34A, 0x24B258, 0x1B6B3A, 0x3EE0A8,
                                0x008080, 0x1EC8E6, 0x5AB4FF, 0x0A84FF, 0x14224A, 0x4B4ACF, 0x8E54E9, 0xC13AD6, 0xFF3880, 0xFF9EB5, 0x7A4B2A, 0xD2B48C, 0 };

/* colour picker (Zune's colour wheel + sliders + preview) next to the colour list */
static void PalSet(Object *pk, ULONG hex)
{
    if (!pk) return;
    set(pk, MUIA_Coloradjust_Red,   ((hex >> 16) & 0xFF) * 0x01010101UL);
    set(pk, MUIA_Coloradjust_Green, ((hex >> 8)  & 0xFF) * 0x01010101UL);
    set(pk, MUIA_Coloradjust_Blue,  (hex & 0xFF) * 0x01010101UL);
}
static Object *PalPicker(ULONG hex)
{
    Object *o = ColoradjustObject,
        MUIA_Coloradjust_Red,   ((hex >> 16) & 0xFF) * 0x01010101UL,
        MUIA_Coloradjust_Green, ((hex >> 8)  & 0xFF) * 0x01010101UL,
        MUIA_Coloradjust_Blue,  (hex & 0xFF) * 0x01010101UL,
    End;
    return o ? o : HVSpace;
}
/* the colour the user chose: a picker colour that differs from the current one wins, otherwise the list */
static ULONG PalRead(LONG *sColor, ULONG prev, Object *cy, Object *pk)
{
    ULONG picked = (((ULONG)XGET(pk, MUIA_Coloradjust_Red) >> 24) << 16) | (((ULONG)XGET(pk, MUIA_Coloradjust_Green) >> 24) << 8) | ((ULONG)XGET(pk, MUIA_Coloradjust_Blue) >> 24);
    LONG c = (LONG)XGET(cy, MUIA_Cycle_Active);
    {   /* the picker may round a little: only a clear change counts */
        int i, moved = 0;
        for (i = 0; i < 3; i++) { int sh = 16 - 8 * i, d = (int)((picked >> sh) & 0xFF) - (int)((prev >> sh) & 0xFF); if (d < -3 || d > 3) moved = 1; }
        if (moved) { *sColor = PAL_N; return picked; }
    }
    *sColor = c;
    if (c >= 0 && c < PAL_N) return PalHex[c];
    return prev;
}
#endif
