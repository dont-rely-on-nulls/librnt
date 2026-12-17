CC = clang
CPPFLAGS += -Iinclude
CFLAGS ?= -O2 -g
CFLAGS += -std=c17 -Wall -Wextra -Wpedantic
PREFIX ?= /usr/local

OBJECTS := $(patsubst src/%.c,build/%.o,$(wildcard src/*.c))

.PHONY: all install clean
all: build/main

build/main: $(OBJECTS)
	$(CC) $(LDFLAGS) $^ -o $@

build/%.o: src/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

install: all
	install -d $(DESTDIR)$(PREFIX)/bin $(DESTDIR)$(PREFIX)/share/licenses/librnt
	install -m 755 build/main $(DESTDIR)$(PREFIX)/bin/
	install -m 644 LICENSE $(DESTDIR)$(PREFIX)/share/licenses/librnt/

clean:
	rm -rf build

-include $(OBJECTS:.o=.d)
