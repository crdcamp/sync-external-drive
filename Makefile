CC      := cc
CFLAGS  := -Wall -Wextra -Iinclude
SRC     := src/main.c src/sync.c src/arena.c
TARGET  := src/sync

main:
	$(CC) $(CFLAGS) $(SRC) -o $(TARGET)

debug:
	$(CC) $(CFLAGS) -g -O0 -fsanitize=address,undefined -fno-omit-frame-pointer $(SRC) -o $(TARGET)

run:
	time ./$(TARGET)

clean:
	rm -f $(TARGET)

.PHONY: main debug run clean
