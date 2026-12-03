# The network folder against real servers, in kaiphotos-nettest (Dockerfile here):
#   docker run --rm ... kaiphotos-nettest make -C tests/net run
CC      ?= gcc
SRC     := ../../source
SAN     := -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer
CFLAGS  := -DKAIPHOTOS_VERSION=\"test\" -std=gnu11 -g -O1 -Wall -Wextra -fwrapv -pthread -I$(SRC) -I../../third_party \
           -I/opt/plain/include $(SAN) -Wno-deprecated-declarations
NET     := dav.c davnet.c smbnet.c md4.c net.c nclogin.c copyname.c transfer.c transfernet.c
SCAN    := photoscan.c capture.c capsmem.c photoindex.c fileio.c civil.c orient.c exif.c imgprobe.c imgscale.c \
           imgdecode.c imgjpeg.c imgpng.c imgwebp.c imggif.c lang.c worker.c util.c
LIBS    := /usr/local/lib/libsmb2.a -lcurl /opt/plain/lib/libjpeg.a /opt/plain/lib/libpng16.a /opt/plain/lib/libwebp.a \
           /opt/plain/lib/libsharpyuv.a -lz -lm
OBJDIR  := build
PHOTOS  := /tmp/kaiphotos_net_photos
UPLOAD  := /tmp/kaiphotos_net_upload
# GCC 12's ASan can hang on kernels with high mmap entropy (tests/Makefile).
NOASLR  := LSAN_OPTIONS=suppressions=lsan.supp setarch $$(uname -m) -R

.PHONY: run

$(OBJDIR)/image_impl.o: $(SRC)/image_impl.c
	@mkdir -p $(OBJDIR)
	$(CC) -O1 -g -I$(SRC) -I../../third_party -c $< -o $@

$(OBJDIR)/nettest: nettest.c $(addprefix $(SRC)/,$(NET) $(SCAN)) $(wildcard $(SRC)/*.h) $(OBJDIR)/image_impl.o
	$(CC) $(CFLAGS) nettest.c $(addprefix $(SRC)/,$(NET) $(SCAN)) ../../third_party/cJSON.c $(OBJDIR)/image_impl.o -o $@ $(SAN) $(LIBS)

run: $(OBJDIR)/nettest
	python3 photos.py $(PHOTOS) /tmp/kaiphotos_net_sd
	sh servers.sh $(PHOTOS) $(UPLOAD)
	$(NOASLR) ./$(OBJDIR)/nettest smb://localhost/photos kaiphotos 1234 smb://localhost/upload
	$(NOASLR) ./$(OBJDIR)/nettest http://localhost/dav kaiphotos 1234 http://localhost/davup
