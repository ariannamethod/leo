CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -pedantic

leo: leo.c
	$(CC) $(CFLAGS) leo.c -lm -pthread -o leo

.PHONY: leo court

court: court.c leo.c
	$(CC) $(CFLAGS) court.c -lm -pthread -o court

neoleo: neoleo.c leo.c
	$(CC) $(CFLAGS) neoleo.c -lm -pthread -o neoleo

.PHONY: neoleo test-neoleo

test-neoleo: neoleo tests/neoleo_test.c neoleo.c leo.c
	$(CC) $(CFLAGS) tests/neoleo_test.c -lm -pthread -o neoleo-test
	./neoleo-test
	python3 tests/neoleo_idle.py

.PHONY: mycelium test-mycelium
mycelium: leo-mycelium

leo-mycelium: neoleo.c leo.c mycelium/island.h mycelium/voice.h mycelium/bank.h mycelium/sleep.h
	$(CC) $(CFLAGS) -DLEO_MYCELIUM neoleo.c -lm -pthread -o $@

test-mycelium: mycelium neoleo
	$(CC) $(CFLAGS) mycelium/test.c -lm -pthread -o leo-island-test
	./leo-island-test
	python3 mycelium/sleep_test.py
	python3 mycelium/visit.py
