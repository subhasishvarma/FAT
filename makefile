CC      = gcc
CFLAGS  = -Wall -Wextra -std=c11 -pedantic

all: diskmanager foosh

diskmanager: diskmanager.c diskutils.h
	$(CC) $(CFLAGS) -o diskmanager diskmanager.c

foosh: foosh.c diskutils.c diskutils.h
	$(CC) $(CFLAGS) -o foosh foosh.c diskutils.c

clean:
	rm -f diskmanager foosh
