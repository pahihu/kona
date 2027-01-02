CC=cc
PREFIX = /usr/local
CFLAGS= #-g
PRODFLAGS = -march=native -flto -O3 #-pg -g3
LIB=libkona.a
SO = so
SOLIB=libkona.$(SO)
PICFLAGS = -fPIC
SHARED_FLAGS = -shared
DYN_RPATH = -Wl,-rpath,'$$ORIGIN'
DEVFLAGS = -O0 -g3 -DDEBUG -Wall
OBJS = \
	  src/0.o src/bswap.o src/c.o src/getline.o src/mt.o src/p.o \
      src/r.o src/k.o src/kc.o src/kr.o src/kx.o src/kg.o src/km.o src/kn.o src/ko.o \
      src/ks.o src/reactive.o src/v.o src/va.o src/vc.o src/vd.o src/vf.o src/vg.o src/vq.o \
      src/md5.o src/regex.o src/re_fail.o src/glob.o

OS := $(shell uname -s | tr "[:upper:]" "[:lower:]")
# Current MinGW/MSYS2 uname strings include the Windows build number.
MINGW64 := $(filter mingw64_nt-% ucrt64_nt-% clang64_nt-%,$(OS))
MINGW32 := $(filter mingw32_nt-%,$(OS))

# Win-64
ifneq ($(MINGW64),)
CC=gcc -DWIN32=1
SO = dll
PICFLAGS =
DYN_RPATH =
PRODFLAGS += -D_FILE_OFFSET_BITS=64
LDFLAGS = -lws2_32 -static -lpthread
OBJS += src/win/mman.o src/win/dlfcn.o src/win/safe-ctype.o src/win/fnmatch.o \
	  src/win/pread.o src/win/usleep.o src/win/sysinfo.o
endif

# Win-32
ifneq ($(MINGW32),)
CC=gcc -DWIN32=1 -D__Kona32__=1
SO = dll
PICFLAGS =
DYN_RPATH =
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
SHARED_FLAGS = -shared -Wl,-soname,libkona.so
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
SHARED_FLAGS = -dynamiclib -Wl,-install_name,@rpath/libkona.dylib
DYN_RPATH = -Wl,-rpath,@loader_path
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

.PHONY: test-database test-ksql test-catalog test-sql test-kapi test-manual test-compat test-compat-harness
test-database: k test-ksql test-catalog test-sql
	python3 tests/database.py ./k

test-ksql: k
	python3 tests/ksql.py ./k

test-catalog: k
	python3 tests/catalog.py ./k

test-sql: k
	python3 tests/sql.py ./k
test-kapi: kapi-test
	./kapi-test
	KONA_NO_IR=1 ./kapi-test

test-manual: k
	python3 tests/manual.py ./k

test-compat: test-compat-harness test-idioms test-k2-reference test-k2-user

test-compat-harness:
	python3 tests/compat-test.py

test-idioms: k
	python3 tests/idioms.py ./k

test-k2-reference: k
	python3 tests/k2-reference.py ./k

test-k2-user: k
	python3 tests/k2-user.py ./k

.PHONY: lib lib_dyn
lib: $(LIB)

lib_dyn: $(SOLIB)

$(LIB): $(OBJS) src/kapi.o
	$(AR) crv $@ $(OBJS) src/kapi.o

PIC_OBJS = $(OBJS:.o=.pic.o) src/kapi.pic.o

$(PIC_OBJS): src/kbuild.h src/incs.h src/ts.h src/k.h Makefile
%.pic.o: %.c
	$(CC) $(CFLAGS) $(PRODFLAGS) $(PICFLAGS) $(CPPFLAGS) -c -o $@ $<

$(SOLIB): $(PIC_OBJS)
	$(CC) $(CFLAGS) $(PRODFLAGS) $(PICFLAGS) $(SHARED_FLAGS) $(PIC_OBJS) -o $@ $(LDFLAGS)

kapi-test: src/kapi-test.o $(LIB)
	$(CC) ${CFLAGS} $^ -o $@ $(LDFLAGS)

k: CFLAGS += $(PRODFLAGS)
k: src/kbuild.h $(OBJS) src/main.o
	$(CC) ${CFLAGS} $(OBJS) src/main.o -o $@ $(LDFLAGS)

# Optional desktop build. fltk-config is only evaluated for kgui.
FLTK_CONFIG ?= fltk-config
FLTK_CXXFLAGS ?= $(shell $(FLTK_CONFIG) --cxxflags)
FLTK_LDFLAGS ?= $(shell $(FLTK_CONFIG) --ldflags)
FLTK_STATIC_LDFLAGS ?= $(shell $(FLTK_CONFIG) --ldstaticflags)
GUI_BIN = kgui
GUI_STATIC_BIN = kgui-static
GUI_PACKAGE_BIN = $(GUI_BIN)
GUI_STATIC_SYSTEM_LDFLAGS =
ifneq ($(MINGW64)$(MINGW32),)
GUI_BIN = kgui.exe
GUI_STATIC_BIN = kgui-static.exe
GUI_PACKAGE_BIN = $(GUI_STATIC_BIN)
# Keep ordinary kgui usable from a console; make the release binary
# a native GUI-subsystem executable with static compiler runtimes.
GUI_STATIC_SYSTEM_LDFLAGS = -static -mwindows
.PHONY: kgui kgui-static
kgui: $(GUI_BIN)
kgui-static: $(GUI_STATIC_BIN)
endif
ifeq ($(OS),darwin)
GUI_PACKAGE_BIN = $(GUI_STATIC_BIN)
endif
GUI_DIST ?= dist
PYTHON ?= python3
# Only desktop variants of the core objects have console I/O hooks.
GUI_CORE = src/0.o src/c.o src/k.o src/kc.o src/kg.o src/km.o src/kn.o src/ko.o src/ks.o src/kx.o src/p.o src/r.o src/v.o src/vd.o src/vg.o src/vf.o
GUI_OBJS = $(filter-out $(GUI_CORE),$(OBJS)) $(GUI_CORE:.o=.gui.o) src/gui.o

$(GUI_BIN): CFLAGS += $(PRODFLAGS)
$(GUI_BIN): src/kbuild.h $(GUI_OBJS) src/gui_fltk.o
	$(CXX) $(CFLAGS) $(GUI_OBJS) src/gui_fltk.o -o $@ $(LDFLAGS) $(FLTK_LDFLAGS)

$(GUI_STATIC_BIN): CFLAGS += $(PRODFLAGS)
$(GUI_STATIC_BIN): src/kbuild.h $(GUI_OBJS) src/gui_fltk.o
	$(CXX) $(CFLAGS) $(GUI_OBJS) src/gui_fltk.o -o $@ $(LDFLAGS) $(GUI_STATIC_SYSTEM_LDFLAGS) $(FLTK_STATIC_LDFLAGS)

.PHONY: package-gui test-gui-package install-gui
package-gui: $(GUI_PACKAGE_BIN)
	$(PYTHON) misc/package-gui.py --binary "$(GUI_PACKAGE_BIN)" --output "$(GUI_DIST)" $(if $(FLTK_LICENSE),--fltk-license "$(FLTK_LICENSE)")

# A conventional Unix desktop installation; separate from headless install.
install-gui: $(GUI_BIN)
	@test "$(OS)" = linux || { echo "Use package-gui on macOS and Windows"; exit 1; }
	install -d "$(DESTDIR)$(PREFIX)/bin" "$(DESTDIR)$(PREFIX)/share/applications" "$(DESTDIR)$(PREFIX)/share/doc/kona" "$(DESTDIR)$(PREFIX)/share/kona/examples"
	install -m 755 "$(GUI_BIN)" "$(DESTDIR)$(PREFIX)/bin/kgui"
	install -m 644 misc/org.kona.kgui.desktop "$(DESTDIR)$(PREFIX)/share/applications/"
	install -m 644 doc/GUI.md LICENSE "$(DESTDIR)$(PREFIX)/share/doc/kona/"
	install -m 644 misc/gui-*.k "$(DESTDIR)$(PREFIX)/share/kona/examples/"

test-gui-package:
	$(PYTHON) tests/gui-package.py

src/%.gui.o: src/%.c src/gui.h src/ts.h src/incs.h src/k.h Makefile
	$(CC) $(CFLAGS) $(CPPFLAGS) -DKONA_GUI -c -o $@ $<

# Keep the optional object dependencies in sync with the core build.
src/kc.gui.o src/kx.gui.o src/c.gui.o src/p.gui.o: src/kr.h
src/c.gui.o src/kx.gui.o src/km.gui.o src/v.gui.o src/vd.gui.o: src/reactive.h

src/gui.o: src/gui.c src/gui.h src/reactive.h
src/gui_fltk.o: src/gui_fltk.cpp src/gui.h src/gui_path_cache.h
	$(CXX) -O2 $(CXXFLAGS) -std=c++11 $(FLTK_CXXFLAGS) -c -o $@ $<

.PHONY: test-gui
test-gui: CFLAGS += $(PRODFLAGS)
test-gui: src/kbuild.h $(GUI_OBJS)
	$(CC) $(CFLAGS) -Isrc tests/gui.c $(GUI_OBJS) -o k_gui_test $(LDFLAGS)
	./k_gui_test
	KONA_NO_IR=1 ./k_gui_test
	$(RM) k_gui_test k_gui_test.exe

.PHONY: test-gui-path
test-gui-path:
	$(CXX) $(CXXFLAGS) -std=c++11 -Isrc tests/gui-path.cpp -o k_gui_path_test
	./k_gui_path_test
	$(RM) k_gui_path_test k_gui_path_test.exe

.PHONY: test-gui-notebook
test-gui-notebook: $(GUI_BIN)
	$(PYTHON) tests/gui-notebook.py "$(GUI_BIN)"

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

k_dyn: src/kbuild.h $(SOLIB) src/main.o
	$(CC) $(CFLAGS) src/main.o ./$(SOLIB) $(DYN_RPATH) -o $@ $(LDFLAGS)

src/kbuild.h: Makefile
	$(RM) $@
	echo "#define KBUILD_DATE \"`date +%Y-%m-%d`\"" >$@
	echo "#define KBUILD_OS \"`uname`\"" >>$@
	echo "#define KBUILD_ARCH \"`uname -m`\"" >>$@

test: k_test

install:
	install k $(PREFIX)/bin/k

clean:
	$(RM) k kgui kgui-static k_gui_test k_gui_ipc_test k_gui_path_test k_test k_pool_test *.exe src/kbuild.h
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
ifneq ($(MINGW64),)
src/win/dlfcn.c: src/win/dlfcn.h
src/win/mman.c: src/win/mman.h
src/win/safe-ctype.c: src/win/safe-ctype.h
src/win/fnmatch.c: src/win/fnmatch.h src/win/safe-ctype.h src/win/ansidecl.h
src/*.o: src/incs.h src/ts.h Makefile src/k.h src/win/mman.h src/win/dlfcn.h
endif

ifneq ($(MINGW32),)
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
src/kapi.o src/kapi.pic.o src/kapi-test.o: src/kona.h
src/kapi.c: src/kona.h

# Linux/macOS regression of the dynamically loaded FFI path.
.PHONY: test-ffi
test-ffi: k_dyn
	python3 tests/ffi.py ./k_dyn "$(CC)" "$(SO)"

# DO NOT DELETE
