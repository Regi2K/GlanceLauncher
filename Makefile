# MSYS2 (Windows) and Linux
LIBS = $(shell pkg-config --cflags --libs sdl2 SDL2_ttf SDL2_image)
ifeq ($(OS),Windows_NT)
LIBS += -lpsapi -mwindows
endif
glance: src/glance.c
	$(CC) -Os -s -Wall src/glance.c -o glance $(LIBS)
