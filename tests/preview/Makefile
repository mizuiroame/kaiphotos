# Renders UI screenshots on the host and checks every touch target and button path:
#   make -C tests/preview          in kaiphotos-host
# Writes build/*.ppm; convert them to PNG with any image tool.
CC      ?= gcc
SRC     := ../../source
OUT     := build
SAN     := -O1 -fsanitize=address,undefined -fno-omit-frame-pointer
CFLAGS  := -std=gnu11 -g -Wall -Wextra -fwrapv \
           -DKAIPHOTOS_VERSION=\"preview\" -I$(SRC) -I../../third_party -I$(OUT) -I/opt/plain/include
LIBS    := /opt/plain/lib/libjpeg.a /opt/plain/lib/libpng16.a /opt/plain/lib/libwebp.a /opt/plain/lib/libsharpyuv.a -lz -lm
UI_SRC  := ui_brand.c gfx.c gfx_tiles.c font.c ui.c ui_grid.c ui_photo.c ui_info.c ui_menu.c ui_settings.c ui_common.c \
           ui_buttons.c ui_hit.c ui_notice.c util.c app.c app_grid.c app_viewer.c app_viewerinput.c app_menu.c \
           app_settings.c config.c settings.c theme.c background.c lang.c notice.c kinetic.c touch.c datetext.c civil.c \
           orient.c exif.c imgprobe.c imgscale.c imgdecode.c imgjpeg.c imgpng.c imgwebp.c imggif.c image_impl.c fileio.c \
           favorites.c photoindex.c timeline.c album.c gridlayout.c viewer.c slideshow.c thumbs.c capture.c capsmem.c \
           update.c app_update.c app_network.c app_nextcloud.c ui_nextcloud.c nclogin.c dav.c md4.c \
           app_send.c app_share.c ui_send.c copyname.c
EMBED   := about_icon_png brand_seal_png brand_word_png font_regular_ttf font_bold_ttf share_css share_js

.PHONY: run english shots clean

# Every language in data/ too, each in build/<id>: what no longer fits shows.
# For Japanese, Chinese and Korean, KAIPHOTOS_CJK_FONT names a font with them
# (font_system_host.c); without one, their text draws as boxes. CJK_JA, CJK_KO
# and CJK_ZH name one for each (for example Windows' fonts, mounted read-only:
#   -v C:/Windows/Fonts:/fonts:ro ... make -C tests/preview CJK_JA=/fonts/msgothic.ttc
#   CJK_KO=/fonts/malgun.ttf CJK_ZH=/fonts/msyh.ttc); they're never copied here.
LANGS   := $(patsubst ../../data/lang_%.txt,%,$(wildcard ../../data/lang_*.txt))
NOASLR  := setarch $$(uname -m) -R
CJK_JA  ?=
CJK_KO  ?=
CJK_ZH  ?=

# English with the sanitizers; the other languages without, for their speed.
run: $(OUT)/preview $(OUT)/preview_fast
	$(NOASLR) ./$(OUT)/preview $(OUT)
	@for l in $(LANGS); do \
		case $$l in ja) f="$(CJK_JA)";; ko) f="$(CJK_KO)";; zh) f="$(CJK_ZH)";; *) f="";; esac; \
		mkdir -p $(OUT)/$$l && KAIPHOTOS_CJK_FONT=$$f KAI_LANG_FILE=../../data/lang_$$l.txt \
			./$(OUT)/preview_fast $(OUT)/$$l || exit 1; done

english: $(OUT)/preview
	$(NOASLR) ./$(OUT)/preview $(OUT)

shots: $(OUT)/preview_fast
	@mkdir -p $(OUT)/shots
	KAI_SHOTS=1 ./$(OUT)/preview_fast $(OUT)/shots

$(OUT)/%_png.c: ../../data/%.png embed.py
	python3 embed.py $< $(OUT) $*_png

$(OUT)/%_ttf.c: ../../data/%.ttf embed.py
	python3 embed.py $< $(OUT) $*_ttf

$(OUT)/%_css.c: ../../data/%.css embed.py
	python3 embed.py $< $(OUT) $*_css

$(OUT)/%_js.c: ../../data/%.js embed.py
	python3 embed.py $< $(OUT) $*_js

SOURCES := $(addprefix $(OUT)/,$(addsuffix .c,$(EMBED))) preview.c preview_paths.c preview_menus.c preview_scenes.c preview_network.c preview_send.c stubs.c stubs_net.c stubs_send.c font_system_host.c ../../third_party/qrcodegen.c ../../third_party/cJSON.c $(addprefix $(SRC)/,$(UI_SRC))

$(OUT)/preview: $(SOURCES) stubs.h preview.h $(wildcard $(SRC)/*.h)
	$(CC) $(CFLAGS) $(SAN) $(SOURCES) -o $@ $(LIBS) $(SAN)

$(OUT)/preview_fast: $(SOURCES) stubs.h preview.h $(wildcard $(SRC)/*.h)
	$(CC) $(CFLAGS) -O2 $(SOURCES) -o $@ $(LIBS)

clean:
	rm -rf $(OUT)
