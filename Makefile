CC=cc
PREFIX = /usr/local
CFLAGS= #-g
PRODFLAGS = -march=native -flto -O3 #-pg -g3
LIB=libkona.a
SOLIB=libkona.$(SO)
DEVFLAGS = -O0 -g3 -DDEBUG -Wall
OBJS = \
	  src/0.o src/bswap.o src/c.o src/getline.o src/mt.o src/p.o \
      src/r.o src/k.o src/kc.o src/kr.o src/kx.o src/kg.o src/km.o src/kn.o src/ko.o \
      src/ks.o src/reactive.o src/v.o src/va.o src/vc.o src/vd.o src/vf.o src/vg.o src/vq.o \
      src/md5.o src/regex.o src/re_fail.o src/glob.o

OS := $(shell uname -s | tr "[:upper:]" "[:lower:]")

# Win-64
ifeq (mingw64_nt-10.0,$(OS))
CC=gcc -DWIN32=1
PRODFLAGS += -D_FILE_OFFSET_BITS=64
LDFLAGS = -lws2_32 -static -lpthread
OBJS += src/win/mman.o src/win/dlfcn.o src/win/safe-ctype.o src/win/fnmatch.o \
	  src/win/pread.o src/win/usleep.o src/win/sysinfo.o
endif

# Win-32
ifeq (mingw32_nt-10.0,$(OS))
CC=gcc -DWIN32=1 -D__Kona32__=1
LDFLAGS = -lws2_32 -lpthread
OBJS += src/win/mman.o src/win/dlfcn.o src/win/safe-ctype.o src/win/fnmatch.o \
	  src/win/pread.o src/win/usleep.o src/win/sysinfo.o
endif

ifeq (android,$(OS))
CC=arm-linux-androideabi-gcc
LDFLAGS = -Wl,--gc-sections -Wl,-z,nocopyreloc -lgcc -no-canonical-prefixes \
          -Wl,--no-undefined -Wl,-z,noexecstack -Wl,-z,relro -Wl,-z,now -mthumb \
          -lc -lm -ldl
CFLAGS += -fPIE -fpic -ffunction-sections -funwind-tables -fstack-protector \
          -no-canonical-prefixes -mtune=xscale -msoft-float -mthumb \
          -fomit-frame-pointer -fno-strict-aliasing
endif

ifeq (linux,$(OS))
CFLAGS += -pthread
LDFLAGS = -lm -ldl -lpthread
SO = so
endif

ifeq (freebsd,$(OS))
CFLAGS += -pthread
LDFLAGS = -lm
endif

ifeq (openbsd,$(OS))
CFLAGS += -pthread
LDFLAGS = -lm
endif

ifeq (darwin,$(OS))
LDFLAGS = -lm
PRODFLAGS += -fomit-frame-pointer -O3
SO = dylib
endif

ifeq (cygwin_nt-6.3,$(OS))
LDFLAGS = -lm
endif

ifeq (sunos,$(OS))
LDFLAGS += -lsocket
PRODFLAGS += -fast
endif

# k_test versions of OBJS
OBJS_T= $(shell echo ${OBJS} | sed -e "s/\.o/.t.o/g")

all: k k_test

.PHONY: test-network test-compiled test-idioms test-k2-reference test-k2-user test-parallel test-parallel-pools
test-parallel: k test-parallel-pools
	python3 tests/parallel.py ./k

test-parallel-pools: $(OBJS)
	$(CC) $(CFLAGS) $(PRODFLAGS) -Isrc tests/parallel-pools.c $(OBJS) -o k_pool_test $(LDFLAGS)
	./k_pool_test
	$(RM) k_pool_test k_pool_test.exe

src/tests.t.o: tests/parallel-pools.h
src/reactive.o src/reactive.t.o src/c.o src/c.t.o src/km.o src/km.t.o src/kx.o src/kx.t.o src/v.o src/v.t.o src/vd.o src/vd.t.o: src/reactive.h
src/kr.o src/kr.t.o src/kc.o src/kc.t.o src/kx.o src/kx.t.o src/p.o src/p.t.o src/c.o src/c.t.o: src/kr.h

test-network: k
	python3 tests/networking.py ./k

.PHONY: test-reactive test-kr test-debugger
test-debugger: k
	python3 tests/debugger.py ./k

test-reactive: k
	python3 tests/reactive.py ./k

test-kr: k
	python3 tests/kr.py ./k

test-compiled: k
	python3 tests/compiled.py ./k

test-idioms: k
	python3 tests/idioms.py ./k

test-k2-reference: k
	python3 tests/k2-reference.py ./k

test-k2-user: k
	python3 tests/k2-user.py ./k

lib: $(LIB)

lib_dyn: $(SOLIB)

$(LIB): $(OBJS) src/kapi.o
	$(AR) crv $@ $(OBJS) src/kapi.o

$(SOLIB): $(OBJS) src/kapi.o
	$(CC) ${CFLAGS} $(OBJS) src/kapi.o -shared -o $@ $(LDFLAGS)

kapi-test: src/kapi-test.o $(LIB)
	$(CC) ${CFLAGS} $^ -o $@ -L. -lkona $(LDFLAGS)

k: CFLAGS += $(PRODFLAGS)
k: src/kbuild.h $(OBJS) src/main.o
	$(CC) ${CFLAGS} $(OBJS) src/main.o -o $@ $(LDFLAGS)

# Optional desktop build. fltk-config is only evaluated for kgui.
FLTK_CONFIG ?= fltk-config
FLTK_CXXFLAGS ?= $(shell $(FLTK_CONFIG) --cxxflags)
FLTK_LDFLAGS ?= $(shell $(FLTK_CONFIG) --ldflags)
# Only desktop variants of the core objects have console I/O hooks.
GUI_CORE = src/0.o src/c.o src/k.o src/kc.o src/kg.o src/km.o src/kn.o src/ko.o src/ks.o src/kx.o src/p.o src/r.o src/v.o src/vd.o src/vg.o src/vf.o
GUI_OBJS = $(filter-out $(GUI_CORE),$(OBJS)) $(GUI_CORE:.o=.gui.o) src/gui.o

kgui: CFLAGS += $(PRODFLAGS)
kgui: src/kbuild.h $(GUI_OBJS) src/gui_fltk.o
	$(CXX) $(CFLAGS) $(GUI_OBJS) src/gui_fltk.o -o $@ $(LDFLAGS) $(FLTK_LDFLAGS)

src/%.gui.o: src/%.c src/gui.h src/ts.h src/incs.h src/k.h Makefile
	$(CC) $(CFLAGS) $(CPPFLAGS) -DKONA_GUI -c -o $@ $<

# Keep the optional object dependencies in sync with the core build.
src/kc.gui.o src/kx.gui.o src/c.gui.o src/p.gui.o: src/kr.h
src/c.gui.o src/kx.gui.o src/km.gui.o src/v.gui.o src/vd.gui.o: src/reactive.h

src/gui.o: src/gui.c src/gui.h src/reactive.h
src/gui_fltk.o: src/gui_fltk.cpp src/gui.h
	$(CXX) -O2 $(CXXFLAGS) -std=c++11 $(FLTK_CXXFLAGS) -c -o $@ $<

.PHONY: test-gui
test-gui: CFLAGS += $(PRODFLAGS)
test-gui: src/kbuild.h $(GUI_OBJS)
	$(CC) $(CFLAGS) -Isrc tests/gui.c $(GUI_OBJS) -o k_gui_test $(LDFLAGS)
	./k_gui_test
	KONA_NO_IR=1 ./k_gui_test
	$(RM) k_gui_test k_gui_test.exe

.PHONY: test-gui-ipc
test-gui-ipc: CFLAGS += $(PRODFLAGS)
test-gui-ipc: src/kbuild.h $(GUI_OBJS)
	$(CC) $(CFLAGS) -Isrc tests/gui-ipc-driver.c $(GUI_OBJS) -o k_gui_ipc_test $(LDFLAGS)
	python3 tests/gui-ipc.py ./k_gui_ipc_test
	KONA_NO_IR=1 python3 tests/gui-ipc.py ./k_gui_ipc_test
	$(RM) k_gui_ipc_test k_gui_ipc_test.exe

k_test: CFLAGS = $(DEVFLAGS)
k_test: src/kbuild.h $(OBJS_T) src/main.t.o src/tests.t.o
	$(CC) ${CFLAGS} $(OBJS_T) src/main.t.o src/tests.t.o -o $@ $(LDFLAGS)

k_dyn: CFLAGS += $(PRODFLAGS)
k_dyn: src/kbuild.h $(SOLIB) src/main.o
	$(CC) ${CFLAGS} $(SOLIB) src/main.o -rdynamic -o $@ $(LDFLAGS)

src/kbuild.h: Makefile
	$(RM) $@
	echo "#define KBUILD_DATE \"`date +%Y-%m-%d`\"" >$@
	echo "#define KBUILD_OS \"`uname`\"" >>$@
	echo "#define KBUILD_ARCH \"`uname -m`\"" >>$@

test: k_test

install:
	install k $(PREFIX)/bin/k

clean:
	$(RM) k kgui k_gui_test k_gui_ipc_test k_test k_pool_test *.exe src/kbuild.h
	$(RM) src/*.o src/win/*.o
	$(RM) -r k.dSYM k_test.dSYM 
	$(RM) kapi-test k_dyn
	$(RM) $(LIB) $(SOLIB)

TAGS: *.c *.h
	etags *.[ch]

%.t.o: %.c
	$(CC) $(CFLAGS) -c $(CPPFLAGS) -o $@ $<

.PHONY: all clean install android-debug

# Dependencies.
ifeq (mingw64_nt-10.0,$(OS))
src/win/dlfcn.c: src/win/dlfcn.h
src/win/mman.c: src/win/mman.h
src/win/safe-ctype.c: src/win/safe-ctype.h
src/win/fnmatch.c: src/win/fnmatch.h src/win/safe-ctype.h src/win/ansidecl.h
src/*.o: src/incs.h src/ts.h Makefile src/k.h src/win/mman.h src/win/dlfcn.h
endif

ifeq (mingw32_nt-10.0,$(OS))
src/win/dlfcn.c: src/win/dlfcn.h
src/win/mman.c: src/win/mman.h
src/win/safe-ctype.c: src/win/safe-ctype.h
src/sin/fnmatch.c: src/win/fnmatch.h src/win/safe-ctype.h src/win/ansidecl.h
src/*.o: src/incs.h src/ts.h Makefile src/k.h src/win/mman.h src/win/dlfcn.h
endif

ifeq (linux,$(OS))
src/*.o: src/incs.h src/ts.h Makefile src/k.h
endif

ifeq (freebsd,$(OS))
src/*.o: src/incs.h src/ts.h Makefile src/k.h
endif

ifeq (openbsd,$(OS))
src/*.o: src/incs.h src/ts.h Makefile src/k.h
endif

ifeq (darwin,$(OS))
src/*.o: src/incs.h src/ts.h Makefile src/k.h
endif

ifeq (sunos,$(OS))
src/*.o: src/incs.h src/ts.h Makefile src/k.h
endif

src/0.c: src/0.h src/kn.h src/km.h src/v.h src/vf.h
src/c.c: src/c.h
src/getline.c: src/0.h src/getline.h
src/k.c: src/r.h src/kc.h src/kx.h src/kg.h src/km.h src/kn.h src/ko.h src/ks.h \
         src/tests.h src/v.h src/va.h src/vc.h src/vd.h src/vf.h src/vg.h src/vq.h
src/kc.c: src/kc.h src/kn.h src/kx.h
src/kx.c: src/kx.h src/km.h src/vf.h
src/kg.c: src/kg.h src/km.h
src/km.c: src/km.h
src/kn.c: src/kn.h
src/ko.c: src/km.h src/ko.h
src/ks.c: src/ks.h
src/p.c: src/km.h src/p.h src/v.h src/vf.h
src/r.c: src/r.h src/kn.h src/kx.h src/va.h src/vf.h src/vg.h
src/tests.c: src/tests.h src/0.h src/km.h src/ko.h src/kx.h
src/v.c: src/scalar.h src/km.h src/0.h src/v.h
src/va.c: src/scalar.h src/r.h src/vc.h
src/vc.c: src/scalar.h src/km.h src/ko.h src/vc.h
src/vd.c: src/km.h src/p.h src/r.h src/v.h src/vd.h
src/vf.c: src/km.h src/vf.h
src/vg.c: src/kg.h src/km.h src/vg.h src/vc.h
src/vq.c: src/r.h src/v.h src/vq.h
src/kapi.c: src/kona.h

# DO NOT DELETE
