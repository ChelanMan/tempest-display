#!/bin/sh
# Tests that run on a computer. Needs LVGL v9.4.0 in components/lvgl and cJSON (from ESP-IDF).
set -e
cd "$(dirname "$0")/.."
J=${CJSON:-$IDF_PATH/components/json/cJSON}; L=components/lvgl; mkdir -p tests/out tests/obj
gcc -Wall -Wextra -Wno-unused-parameter -g -fsanitize=address,undefined -Imain -I$J tests/test_model.c main/model.c main/wx.c $J/cJSON.c -lm -o tests/run_model
tests/run_model
gcc -Wall -Wextra -g -fsanitize=address,undefined -Imain tests/test_form.c main/form.c -o tests/run_form
tests/run_form
gcc -Wall -Wextra -g -fsanitize=address,undefined -Imain tests/test_update.c main/manifest.c -o tests/run_update
tests/run_update
export F="-DLV_CONF_SKIP -DLV_USE_STDLIB_MALLOC=LV_STDLIB_CLIB -DLV_USE_STDLIB_STRING=LV_STDLIB_CLIB -DLV_USE_STDLIB_SPRINTF=LV_STDLIB_CLIB -DLV_FONT_FMT_TXT_LARGE=1 -DLV_USE_QRCODE=1 -DLV_USE_CANVAS=1 -I$L -Imain -O1 -g -fsanitize=address"
[ -f tests/obj/done ] || { find -L $L/src -name '*.c' | xargs -P"$(nproc)" -I{} sh -c 'gcc $F -w -c {} -o tests/obj/$(echo {} | md5sum | cut -c1-12).o'; touch tests/obj/done; }
gcc $F -Wall -Itests tests/sim.c main/ui.c main/wx.c main/icons.c main/fonts/*.c tests/obj/*.o -lm -o tests/run_sim
tests/run_sim
