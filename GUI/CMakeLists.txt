SET(SOURCES screens/ui_Screen1.c
    ui.c
    components/ui_comp_hook.c
    ui_helpers.c
    ui_events.c
    images/ui_img_img_20251227_164451_png.c
    images/ui_img_temperature_1_png.c
    images/ui_img_1823885662.c
    images/ui_img_490351287.c
    images/ui_img_2010272647.c
    images/ui_img_1344247683.c
    images/ui_img_147463449.c
    images/ui_img_1979148020.c
    images/ui_img_113248967.c
    images/ui_img_126950024.c
    images/ui_img_1877605424.c
    images/ui_img_741244733.c
    images/ui_img_943077980.c
    fonts/ui_font_Font16.c
    fonts/ui_font_Font20.c
    fonts/ui_font_Font30.c
    fonts/ui_font_Font40.c)

add_library(ui ${SOURCES})
