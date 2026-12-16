#CFLAGS = -Wall -Wunused-parameter -Wpadded -Wextra

main:
	cc -Iinclude src/main.c src/sync.c src/arena.c -o src/sync

debug:
	cc -g -O0 -fsanitize=address,undefined -fno-omit-frame-pointer src/main.c src/sync.c src/arena.c -o src/sync

run:
	time ./src/sync

clean:
	rm -f src/sync
