CC = gcc
CFLAGS = -Wall -Wextra -std=c99 -O2

minic: minic.c
	$(CC) $(CFLAGS) -o $@ $<

run: minic
	./minic examples.ml

clean:
	rm -f minic
