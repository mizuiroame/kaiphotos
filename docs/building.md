# Building and testing

Everything runs in Docker. The NRO is built on
`kaivideo-devkit` (KaiVideo's ffmpeg/Dockerfile), which must be there and isn't changed; the tests need nothing else
(GitHub Actions runs them from a clean checkout, .github/workflows/tests.yml):

    docker build -t kaiphotos-devkit devkit    # the decoders for Switch 2
    docker build -t kaiphotos-host tests       # the same versions for the PC, plain and with ASan

The NRO:

    docker run --rm -v "$PWD:/src" kaiphotos-devkit make -j3

The link map (build/KaiPhotos.map) must take libjpeg, libpng16 and libwebp from
`portlibs/switch2`, not from `portlibs/switch` (old versions with known bugs).
libcurl (the update check) is devkitPro's, as in KaiRadio; cJSON is built from
`third_party/`.

Tests (ASan on the decoders too needs `--security-opt seccomp=unconfined`, as they run
without address randomization):

    make -C tests run                  # unit tests
    make -C tests coverage             # the same, with line coverage per file
    make -C tests fuzz FUZZ_N=1000000 FUZZ_FORMAT=jpeg FUZZ_SEED=7
    make -C tests/preview              # screens, touch targets and flows, in every language
    make -C tests/preview CJK_JA=... CJK_KO=... CJK_ZH=...   # with fonts for Japanese, Korean, Chinese
    make -C tests/preview english      # only in English
    make -C tests/preview shots        # the pictures of docs/screenshots (build/shots)
    make -C tests speed SPEED_FILES="a.jpg b.png"
    python tools/lang_check.py data/lang_es.txt

The fuzzer's formats: exif probe jpeg png webp gif index listing signin (a WebDAV
listing, Nextcloud's sign-in answers). It mutates the test pictures and answers
(tests/make_fixtures.py: generated, no real photos) and anything in tests/corpus.

The network folder against real servers, in one container of its own (Samba with
signing required, Apache WebDAV), with the sanitizers:

    docker build -t kaiphotos-nettest tests/net
    docker run --rm -m 2g --memory-swap 2g --cpus 2 --security-opt seccomp=unconfined         -v "$PWD":/src -w /src kaiphotos-nettest make -C tests/net run
The tests imitate the console's file system (tests/console_fs.c): a file open for
writing can't be opened again, rename doesn't replace, names with other than ASCII
aren't listed.

`tools/make_testphotos.py` makes photos to try on the console; `tools/make_icon.py`
draws the icon.
