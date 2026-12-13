# ----------------------------------------------------------------------------
# Neonfall — ambient 2D cyberpunk city diorama
#
#   make         build the program
#   make run     build and run it
#   make tools   build the debug tools (worlddump, repro, logotest)
#   make clean   remove build artifacts
#   make distclean  also remove the fetched raylib and the local sysroot
#
# Raylib policy: if a system raylib >= RAYLIB_VERSION is found via pkg-config,
# it is used directly. Otherwise (not installed, or too old — the normal case
# on Debian) raylib is cloned shallow at the pinned tag into .deps/raylib and
# built as a static library automatically. The bundled build needs the usual
# X11/OpenGL development headers (see README for the package list).
# ----------------------------------------------------------------------------

CC      ?= gcc
BIN      = neonfall
SRC      = $(wildcard src/*.c)
OBJ      = $(SRC:.c=.o)

CFLAGS  += -std=c11 -Wall -Wextra -O2
# v10: track header dependencies so stale objects can never hide a compile
# error (the old rule rebuilt every object on ANY header change, which made
# full rebuilds slow AND let stale objects mask a broken call site)
CFLAGS  += -MMD -MP

# Draw-call instrumentation: every raylib draw API call Neonfall makes is
# routed through glcount.c wrappers that count calls + estimated primitives
# (printed in the FPS overlay). raylib-internal calls are not affected.
WRAPFLAGS = -Wl,--wrap=rlSetTexture,--wrap=BeginScissorMode,--wrap=EndScissorMode,--wrap=DrawRectangle,--wrap=DrawRectangleLines,--wrap=DrawRectangleGradientV,--wrap=DrawLine,--wrap=DrawLineEx,--wrap=DrawLineStrip,--wrap=DrawCircle,--wrap=DrawCircleLines,--wrap=DrawEllipse,--wrap=DrawPixel,--wrap=DrawTriangle,--wrap=DrawTriangleStrip,--wrap=DrawTextEx,--wrap=DrawTextureRec,--wrap=DrawTexturePro
LDFLAGS += $(WRAPFLAGS)

# The raylib version Neonfall builds against (bump here; source has a
# matching compile-time guard).
RAYLIB_VERSION ?= 6.2

# --- raylib detection: system raylib >= RAYLIB_VERSION? ---------------------
RAYLIB_MIN_MAJOR := $(word 1,$(subst ., ,$(RAYLIB_VERSION)))
RAYLIB_MIN_MINOR := $(word 2,$(subst ., ,$(RAYLIB_VERSION)))
SYSTEM_RAYLIB_VER := $(shell pkg-config --modversion raylib 2>/dev/null)
SYSTEM_RAYLIB_OK := $(shell [ -n "$(SYSTEM_RAYLIB_VER)" ] && awk -F. \
    'BEGIN { exit !($$1 > $(RAYLIB_MIN_MAJOR) || \
                   ($$1 == $(RAYLIB_MIN_MAJOR) && $$2 >= $(RAYLIB_MIN_MINOR))) }' \
    "$(SYSTEM_RAYLIB_VER)" && echo 1)

ifeq ($(SYSTEM_RAYLIB_OK),1)
    $(info Neonfall: using system raylib $(SYSTEM_RAYLIB_VER))
    RAYLIB_CFLAGS := $(shell pkg-config --cflags raylib)
    RAYLIB_LIBS   := $(shell pkg-config --libs raylib)
    RAYLIB_LIB    :=
else
    RAYLIB_CLONE  := .deps/raylib
    RAYLIB_DIR    := $(RAYLIB_CLONE)/src
    RAYLIB_CFLAGS := -I$(RAYLIB_DIR)
    # Versioned .so names: work even without the -dev symlink packages.
    RAYLIB_LIBS   := -L$(RAYLIB_DIR) -lraylib \
                     -l:libGL.so.1 -l:libGLX.so.0 -l:libX11.so.6 \
                     -l:libXcursor.so.1 -l:libXrandr.so.2 -l:libXi.so.6 \
                     -l:libXinerama.so.1 -lpthread -lm -ldl -lrt
    RAYLIB_LIB    := $(RAYLIB_DIR)/libraylib.a
    # Sandbox-only helper: locally extracted X11/GL headers (absent on a
    # normal system with the dev packages installed).
    SYSROOT_INC   := $(if $(wildcard third_party/sysroot/usr/include),\
                        -I$(CURDIR)/third_party/sysroot/usr/include,)
endif

all: $(BIN)

$(BIN): $(OBJ) $(RAYLIB_LIB)
	$(CC) -o $@ $(OBJ) $(RAYLIB_LIBS) $(LDFLAGS)

# order-only prereq: with the bundled raylib, objects must not compile before
# the clone/build produced .deps/raylib/src/raylib.h. Header deps come from
# the compiler-generated .d files (-MMD -MP), included below.
%.o: %.c | $(RAYLIB_LIB)
	$(CC) $(CFLAGS) $(RAYLIB_CFLAGS) -c $< -o $@

-include $(OBJ:.o=.d)

# --- automatic raylib fetch + static build -----------------------------------
ifneq ($(RAYLIB_LIB),)
$(RAYLIB_DIR)/Makefile:
	@mkdir -p .deps
	git clone --depth 1 --branch $(RAYLIB_VERSION) \
	    https://github.com/raysan5/raylib.git $(RAYLIB_CLONE)

$(RAYLIB_LIB): $(RAYLIB_DIR)/Makefile
	$(MAKE) -C $(RAYLIB_DIR) PLATFORM=PLATFORM_DESKTOP \
	    CUSTOM_CFLAGS="$(SYSROOT_INC)"
endif

# CI-style test suite. The world selftest is pure CPU; the layout selftest
# and the shot analyzers need a GL context, so run the whole thing inside a
# virtual display:  xvfb-run -a -s "-screen 0 1920x1080x24" make check
check: $(BIN)
	@./$(BIN) --selftest-world
	@./$(BIN) --selftest-settings
	@./$(BIN) --selftest-sim
	@if [ -n "$$DISPLAY" ]; then \
	    ./$(BIN) --selftest-layout && \
	    rm -rf /tmp/nfcheck && ./$(BIN) --selftest 402 /tmp/nfcheck >/dev/null 2>&1 && \
	    python3 tests/scripts/analyze_ground.py /tmp/nfcheck/*.png && \
	    python3 tests/scripts/check_shot.py /tmp/nfcheck/shot_00002.png hud street; \
	else \
	    echo "DISPLAY not set — skipping the layout selftest and shot analyzers"; \
	fi

run: $(BIN)
	./$(BIN)

clean:
	rm -f $(SRC:.c=.o) $(BIN) worlddump repro logotest
	rm -f tests/*.o
	@if [ -d .deps/raylib/src ]; then \
	    $(MAKE) -C .deps/raylib/src clean > /dev/null 2>&1 || true; fi

distclean: clean
	rm -rf .deps third_party/sysroot third_party/debs third_party/tools

.PHONY: all run check tools clean distclean

# --- debug tools (not part of the app) ---------------------------------------
TOOL_LIBS = $(filter-out src/main.o,$(OBJ))
tools: worlddump repro logotest

worlddump: tests/worlddump.c $(TOOL_LIBS) $(RAYLIB_LIB)
	$(CC) $(CFLAGS) $(RAYLIB_CFLAGS) -Isrc tests/worlddump.c $(TOOL_LIBS) \
	    $(RAYLIB_LIBS) -o $@

repro: tests/repro.c $(TOOL_LIBS) $(RAYLIB_LIB)
	$(CC) $(CFLAGS) $(RAYLIB_CFLAGS) -Isrc tests/repro.c $(TOOL_LIBS) \
	    $(RAYLIB_LIBS) -o $@

logotest: tests/logotest.c src/corps.o src/util.o src/stats.o src/glcount.o $(RAYLIB_LIB)
	$(CC) $(CFLAGS) $(RAYLIB_CFLAGS) -Isrc tests/logotest.c \
	    src/corps.o src/util.o src/stats.o src/glcount.o $(RAYLIB_LIBS) -o $@
