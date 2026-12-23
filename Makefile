CC      ?= cc
SAN     ?= 0
CFLAGS  += -std=c11 -Wall -Wextra -Wpedantic -Wno-format-truncation -O2 -g -D_DEFAULT_SOURCE -D_GNU_SOURCE -Iinclude
ifeq ($(SAN),1)
CFLAGS  += -fsanitize=address,undefined -fno-omit-frame-pointer
else
WRAP    := -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free -DHAVE_WRAP
endif
LDLIBS  += -lm -lpthread -ldl

DS      := $(wildcard ds/*.c)
CORE    := vec stack deque dlist hash sort
TFLAGS  := $(foreach s,$(CORE),$(if $(wildcard ds/$(s).c),-DT_$(s)))
ENG     := engine/engine.c engine/scan.c
SHELL_C := shell/main.c shell/ui.c shell/term.c shell/dataset.c shell/audio.c shell/inhibit.c
MA      := build/miniaudio.o
HDRS    := $(wildcard include/*.h shell/*.h engine/*.h)

all: build/nava

build:
	@mkdir -p build

build/miniaudio.o: shell/miniaudio_impl.c vendor/miniaudio.h | build
	$(CC) -O2 -D_DEFAULT_SOURCE -c $< -o $@

build/nava: $(DS) $(ENG) $(SHELL_C) $(MA) $(HDRS) | build
	$(CC) $(CFLAGS) $(DS) $(ENG) $(SHELL_C) $(MA) -o $@ $(LDLIBS)

build/test_ds: tests/test_ds.c tests/memwrap.c $(DS) shell/dataset.c $(HDRS) | build
	$(CC) $(CFLAGS) $(TFLAGS) $(WRAP) -Itests tests/test_ds.c $(if $(WRAP),tests/memwrap.c) $(DS) shell/dataset.c -o $@ $(LDLIBS)

build/perf_ds: tests/perf_ds.c $(DS) shell/dataset.c $(HDRS) | build
	$(CC) $(CFLAGS) $(PERFLIM) tests/perf_ds.c $(DS) shell/dataset.c -o $@ $(LDLIBS)

build/test_engine: tests/test_engine.c $(DS) $(ENG) shell/dataset.c shell/audio.c $(MA) $(HDRS) | build
	$(CC) $(CFLAGS) tests/test_engine.c $(DS) $(ENG) shell/dataset.c shell/audio.c $(MA) -o $@ $(LDLIBS)

build/test_real: tests/test_real.c $(DS) $(ENG) shell/dataset.c shell/audio.c shell/inhibit.c $(MA) $(HDRS) | build
	$(CC) $(CFLAGS) tests/test_real.c $(DS) $(ENG) shell/dataset.c shell/audio.c shell/inhibit.c $(MA) -o $@ $(LDLIBS)

test: build/nava build/test_ds build/test_engine build/test_real
	@sh tests/run.sh

check:
	@$(MAKE) --no-print-directory clean
	@$(MAKE) --no-print-directory SAN=1 test

perf: build/perf_ds
	@./build/perf_ds

run: build/nava
	./build/nava

clean:
	rm -rf build

.PHONY: all test check perf run clean
