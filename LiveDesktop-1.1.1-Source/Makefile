CXX := $(shell command -v x86_64-w64-mingw32-g++-posix || command -v x86_64-w64-mingw32-g++)
F := build/ffmpeg-7.1.6
CXXFLAGS := -std=c++20 -O2 -Wall -Wextra -Wno-missing-field-initializers -DUNICODE -D_UNICODE -DNDEBUG -I$(F) -Isrc -MMD -MP
FF := $(foreach lib,avformat avcodec swscale swresample avutil,$(F)/lib$(lib)/lib$(lib).a)
LIBS := -lole32 -luuid -luser32 -lbcrypt -latomic -lwinmm -lgdi32 -lgdiplus -lcomdlg32 -lshell32 -ladvapi32 -lshlwapi -ldwmapi -lwtsapi32 -lpsapi -lpdh
LINK := -static -municode -Wl,--nxcompat,--dynamicbase,--high-entropy-va
all: dist/LiveDesktop.exe
obj := build/main.o build/shell.o build/media.o build/config.o build/ui.o build/app.res
dist/LiveDesktop.exe: $(obj) $(FF)
	$(CXX) $(LINK) -mwindows -s -o $@ $^ $(LIBS)
build/%.o: src/%.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@
build/tests.o: tests/tests.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@
build/test.exe: build/tests.o build/media.o build/config.o build/shell.o $(FF)
	$(CXX) $(LINK) -o $@ $^ $(LIBS)
build/app.res: src/app.rc src/live.ico src/app.manifest
	x86_64-w64-mingw32-windres -Isrc $< -O coff -o $@
-include build/*.d
