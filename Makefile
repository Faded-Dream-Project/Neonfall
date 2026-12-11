# ----------------------------------------------------------------------------
# Neonfall — ambient 2D cyberpunk city diorama
#
#   make        build the program
#   make run    build and run it
#   make clean  remove build artifacts
#   make distclean  also remove the bundled raylib build and local sysroot
#
# Uses the system raylib when pkg-config can find it; otherwise builds and
# links the bundled raylib 5.5 under third_party/raylib (needs the usual
# X11/OpenGL development headers).
# ----------------------------------------------------------------------------

CC      ?= gcc
BIN      = neonfall
SRC      = $(wildcard src/*.c)
OBJ      = $(SRC:.c=.o)

CFLAGS  += -std=c11 -Wall -Wextra -O2
LDFLAGS +=

# --- raylib detection -------------------------------------------------------
SYSTEM_RAYLIB := $(shell pkg-config --exists raylib && echo 1)

ifeq ($(SYSTEM_RAYLIB),1)
    RAYLIB_CFLAGS := $(shell pkg-config --cflags raylib)
    RAYLIB_LIBS   := $(shell pkg-config --libs raylib)
    RAYLIB_LIB    :=
else
    RAYLIB_DIR    := third_party/raylib/src
    RAYLIB_CFLAGS := -I$(RAYLIB_DIR)
    # Versioned .so names: work even without the -dev symlink packages.
    RAYLIB_LIBS   := -L$(RAYLIB_DIR) -lraylib \
                     -l:libGL.so.1 -l:libGLX.so.0 -l:libX11.so.6 \
                     -l:libXcursor.so.1 -l:libXrandr.so.2 -l:libXi.so.6 \
                     -l:libXinerama.so.1 -lpthread -lm -ldl -lrt
    RAYLIB_LIB    := $(RAYLIB_DIR)/libraylib.a
    # Sandbox-only helper: locally extracted X11/GL headers (empty on a
    # normal system with the dev packages installed).
    SYSROOT_INC   := $(if $(wildcard third_party/sysroot/usr/include),\
                        -I$(CURDIR)/third_party/sysroot/usr/include,)
endif

all: $(BIN)

$(BIN): $(OBJ) $(RAYLIB_LIB)
	$(CC) -o $@ $(OBJ) $(RAYLIB_LIBS) $(LDFLAGS)

%.o: %.c
	$(CC) $(CFLAGS) $(RAYLIB_CFLAGS) -c $< -o $@

$(RAYLIB_LIB):
	$(MAKE) -C $(RAYLIB_DIR) PLATFORM=PLATFORM_DESKTOP \
	    CUSTOM_CFLAGS="$(SYSROOT_INC)"

run: $(BIN)
	./$(BIN)

clean:
	rm -f $(SRC:.c=.o) $(BIN) worlddump
	@if [ -d third_party/raylib/src ]; then \
	    $(MAKE) -C third_party/raylib/src clean > /dev/null 2>&1 || true; fi

distclean: clean
	rm -f third_party/raylib/src/libraylib.a
	rm -rf third_party/sysroot third_party/debs

.PHONY: all run clean distclean

# --- world dump debug tool (not part of the app) ----------------------------
WORLDDUMP_OBJ = $(filter-out src/main.o,$(OBJ))
worlddump: tests/worlddump.c $(WORLDDUMP_OBJ) $(RAYLIB_LIB)
	$(CC) $(CFLAGS) $(RAYLIB_CFLAGS) -Isrc tests/worlddump.c $(WORLDDUMP_OBJ) \
	    $(RAYLIB_LIBS) -o $@
