CC ?= cc
CFLAGS ?= -O2
WARN = -Wall -Wextra
PREFIX ?= /usr/local

notes: notes.c
	$(CC) $(WARN) $(CFLAGS) $(LDFLAGS) -o $@ notes.c

# The tests run a separate build that catches memory mistakes.
notes-test: notes.c
	$(CC) $(WARN) -g -fsanitize=address,undefined -fno-sanitize-recover=all -o $@ notes.c

test: notes-test
	sh tests/test.sh ./notes-test

install: notes
	mkdir -p "$(DESTDIR)$(PREFIX)/bin"
	install -m 755 notes "$(DESTDIR)$(PREFIX)/bin/notes"

uninstall:
	rm -f "$(DESTDIR)$(PREFIX)/bin/notes"

clean:
	rm -f notes notes-test

.PHONY: test install uninstall clean
