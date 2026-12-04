# Host builds of the tests, with sanitizers (in kaiphotos-host, see tests/Dockerfile).
#   make -C tests run        unit tests (ASan and UBSan, decoders with ASan too)
#   make -C tests coverage   the same, then line coverage per file
#   make -C tests fuzz FUZZ_N=100000 FUZZ_FORMAT=jpeg
#   make -C tests speed      decode times as shipped (no sanitizers), for this PC
CC      ?= gcc
SRC     := ../source
SAN     := -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer
WARN    := -Wall -Wextra
DEFS    := -DKAIPHOTOS_VERSION=\"test\"
CFLAGS  := $(DEFS) -std=gnu11 -g -O1 $(WARN) -fwrapv -pthread -I$(SRC) -I../third_party -I. -I/opt/asan/include $(SAN)
LIBS    := /opt/asan/lib/libjpeg.a /opt/asan/lib/libpng16.a /opt/asan/lib/libwebp.a /opt/asan/lib/libsharpyuv.a -lz -lm
PLAIN   := /opt/plain/lib/libjpeg.a /opt/plain/lib/libpng16.a /opt/plain/lib/libwebp.a /opt/plain/lib/libsharpyuv.a -lz -lm
OBJDIR  := build

CORE    := util.c approot.c kinetic.c lang.c notice.c civil.c orient.c exif.c imgprobe.c imgscale.c imgdecode.c imgjpeg.c \
           imgpng.c imgwebp.c imggif.c
TESTED  := $(CORE) fileio.c favorites.c thumbstore.c photoindex.c photoscan.c timeline.c album.c gridlayout.c viewer.c \
           slideshow.c imgload.c worker.c gfx_tiles.c config.c settings.c theme.c background.c gfx.c datetext.c \
           capture.c capsmem.c update.c updaterelease.c dav.c md4.c nclogin.c copyname.c transfer.c httpserve.c shareserver.c sharepage.c sharethumb.c
CORE_TESTS := test_main.c test_approot.c test_kinetic.c test_lang.c test_notice.c test_meta.c test_img.c
TESTS   := $(CORE_TESTS) test_stores.c test_index.c test_timeline.c test_grid.c test_viewer.c test_load.c test_settings.c \
           test_capture.c test_capsmem.c test_netscan.c test_dav.c test_nclogin.c test_update.c test_updaterelease.c test_copy.c test_http.c test_share.c console_fs.c
# The console's file system as far as the app could trip on it (console_fs.c).
WRAP    := -Wl,--wrap=fopen,--wrap=fclose,--wrap=readdir,--wrap=rename

# GCC 12's ASan can hang on kernels with high mmap entropy, so ASLR is off.
# In Docker this needs --security-opt seccomp=unconfined.
NOASLR  := setarch $$(uname -m) -R

.PHONY: run core coverage fuzz speed tsan copycheck clean sharedemo

run: $(OBJDIR)/test_main $(OBJDIR)/fixtures/base.jpg
	$(NOASLR) ./$(OBJDIR)/test_main $(ONLY)

core: $(OBJDIR)/test_core $(OBJDIR)/fixtures/base.jpg
	$(NOASLR) ./$(OBJDIR)/test_core $(ONLY)

coverage: run
	cd $(OBJDIR) && gcov -n *.gcda 2>/dev/null | grep -A1 "File '.*source/" | grep -v "^--"

$(OBJDIR)/fixtures/base.jpg: make_fixtures.py
	python3 make_fixtures.py $(OBJDIR)/fixtures

$(OBJDIR)/image_impl.o: $(SRC)/image_impl.c $(SRC)/image_config.h
	@mkdir -p $(OBJDIR)
	$(CC) -O1 -g -fsanitize=address -fno-omit-frame-pointer -I$(SRC) -I../third_party -c $< -o $@

$(OBJDIR)/test_core: $(CORE_TESTS) check.h fixtures.h $(addprefix $(SRC)/,$(CORE)) $(OBJDIR)/image_impl.o
	$(CC) $(CFLAGS) -DTESTS_CORE_ONLY $(CORE_TESTS) $(addprefix $(SRC)/,$(CORE)) $(OBJDIR)/image_impl.o -o $@ $(SAN) -pthread $(LIBS)

$(OBJDIR)/test_main: $(TESTS) check.h fixtures.h $(addprefix $(SRC)/,$(TESTED)) $(wildcard $(SRC)/*.h) $(OBJDIR)/image_impl.o
	cd $(OBJDIR) && rm -f *.gcda *.gcno && $(CC) $(CFLAGS) --coverage -I.. -I../$(SRC) -I../../third_party $(addprefix ../,$(TESTS)) \
		$(addprefix ../$(SRC)/,$(TESTED)) ../../third_party/cJSON.c image_impl.o -o test_main $(SAN) -pthread $(WRAP) $(LIBS) --coverage

# --- Fuzzing: mutations of the fixtures with a fixed seed (fuzz.c) ---
FUZZ_N      ?= 20000
FUZZ_FORMAT ?= all
FUZZ_SEED   ?= 1
FUZZ_SRC    := exif.c civil.c imgprobe.c imgscale.c imgdecode.c imgjpeg.c imgpng.c imgwebp.c imggif.c photoindex.c fileio.c orient.c capsmem.c dav.c md4.c nclogin.c ../third_party/cJSON.c

$(OBJDIR)/fuzz: fuzz.c $(addprefix $(SRC)/,$(FUZZ_SRC)) $(OBJDIR)/image_impl.o
	$(CC) $(CFLAGS) -O2 fuzz.c $(addprefix $(SRC)/,$(FUZZ_SRC)) $(OBJDIR)/image_impl.o -o $@ $(SAN) $(LIBS)

fuzz: $(OBJDIR)/fuzz $(OBJDIR)/fixtures/base.jpg
	ASAN_OPTIONS=allocator_may_return_null=1:quarantine_size_mb=8 $(NOASLR) ./$(OBJDIR)/fuzz \
		$(OBJDIR)/fixtures $(FUZZ_FORMAT) $(FUZZ_N) $(FUZZ_SEED)

speed: $(OBJDIR)/fixtures/base.jpg
	$(CC) -O2 -std=gnu11 -fwrapv -I$(SRC) -I../third_party -I/opt/plain/include speed.c $(addprefix $(SRC)/,exif.c civil.c \
		imgprobe.c imgscale.c imgdecode.c imgjpeg.c imgpng.c imgwebp.c imggif.c image_impl.c) -o $(OBJDIR)/speed $(PLAIN)
	./$(OBJDIR)/speed $(SPEED_FILES)

clean:
	rm -rf $(OBJDIR)

# Races in the loader and the scanner (ThreadSanitizer, the decoders plain).
TSAN_SRC := $(addprefix $(SRC)/,$(filter-out gfx.c gfx_tiles.c,$(TESTED)))
tsan: $(OBJDIR)/fixtures/base.jpg
	$(CC) $(DEFS) -std=gnu11 -g -O1 -fwrapv -pthread -fsanitize=thread -I$(SRC) -I../third_party -I. -I/opt/plain/include \
		test_threads.c test_load.c test_index.c console_fs.c $(TSAN_SRC) $(SRC)/gfx.c $(SRC)/gfx_tiles.c $(SRC)/image_impl.c ../third_party/cJSON.c \
		-o $(OBJDIR)/test_tsan $(WRAP) $(PLAIN)
	TSAN_OPTIONS=halt_on_error=0:exitcode=66 $(NOASLR) ./$(OBJDIR)/test_tsan

# What the scanner finds in a folder.
$(OBJDIR)/scandump: scandump.c
	$(CC) $(DEFS) -std=gnu11 -O1 -fwrapv -pthread -I$(SRC) -I../third_party -I/opt/plain/include scandump.c \
		$(addprefix $(SRC)/,photoscan.c capture.c capsmem.c dav.c md4.c photoindex.c fileio.c civil.c orient.c exif.c imgprobe.c imgscale.c imgdecode.c \
		imgjpeg.c imgpng.c imgwebp.c imggif.c image_impl.c datetext.c lang.c worker.c) -o $@ $(PLAIN)

# A test copy, as the app will find it on the card: COPY is what goes in sdmc:/switch.
COPY ?= ../testcopy
copycheck:
	@mkdir -p $(OBJDIR)
	$(CC) $(DEFS) -std=gnu11 -O1 -fwrapv -pthread -I$(SRC) -I../third_party -I/opt/plain/include copycheck.c \
		$(addprefix $(SRC)/,approot.c config.c theme.c photoscan.c capture.c capsmem.c dav.c md4.c photoindex.c fileio.c civil.c orient.c exif.c imgprobe.c \
		imgscale.c imgdecode.c imgjpeg.c imgpng.c imgwebp.c imggif.c image_impl.c lang.c worker.c) -o $(OBJDIR)/copycheck $(PLAIN)
	./$(OBJDIR)/copycheck $(COPY) kaiphotos-test/KaiPhotos.nro

# Share on the local network's page with real photos, in a browser (sharedemo.c).
DEMO_PHOTOS  ?= sharedemo
DEMO_LANG    ?= en
DEMO_SECONDS ?= 120
DEMO_SRC     := shareserver.c httpserve.c sharepage.c sharethumb.c copyname.c lang.c fileio.c thumbstore.c util.c exif.c \
                civil.c orient.c imgprobe.c imgscale.c imgdecode.c imgjpeg.c imgpng.c imgwebp.c imggif.c image_impl.c \
                capsmem.c photoindex.c dav.c md4.c worker.c
$(OBJDIR)/sharedemo: sharedemo.c $(addprefix $(SRC)/,$(DEMO_SRC))
	@mkdir -p $(OBJDIR)
	$(CC) $(DEFS) -std=gnu11 -O1 -fwrapv -pthread -I$(SRC) -I../third_party -I/opt/plain/include sharedemo.c \
		$(addprefix $(SRC)/,$(DEMO_SRC)) -o $@ $(PLAIN)

sharedemo: $(OBJDIR)/sharedemo
	./$(OBJDIR)/sharedemo $(DEMO_PHOTOS) $(DEMO_LANG) $(DEMO_SECONDS)
