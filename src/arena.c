#include "../include/arena.h"

/*
 * arena_init
 *
 * Initialize an arena to use `buffer` as its backing memory and mark it empty.
 *
 * Parameters:
 *   arena         - Arena to initialize. Must not be NULL.
 *   buffer        - Backing memory the arena allocates from.
 *   buffer_length - Size of `buffer` in bytes.
 */
void arena_init(Arena *arena, void *buffer, size_t buffer_length) {
    arena->buffer = buffer;
    arena->buffer_length = buffer_length;
    arena->current_offset = 0;
}

/*
 * is_power_of_two
 *
 * Returns true if `x` is a power of two, using the classic bit trick:
 * a power of two has exactly one bit set, so clearing its lowest set bit
 * (`x & (x-1)`) yields zero.
 *
 * Note: this also returns true for 0.
 */
bool is_power_of_two(uintptr_t x) {
    // Fancy bitwise operations
    return (x & (x-1)) == 0;
}

/*
 * align_forward
 *
 * Round the address `ptr` up to the next multiple of `align`. If `ptr` is
 * already aligned it is returned unchanged.
 *
 * Parameters:
 *   ptr   - Address to align.
 *   align - Desired alignment in bytes. Must be a power of two (asserted).
 *
 * Returns: The aligned address, which is >= `ptr`.
 */
uintptr_t align_forward(uintptr_t ptr, size_t align) {
    uintptr_t p, a, modulo;

    assert(is_power_of_two(align));

    p = ptr;
    a = align;
    // Same as using `%`, but faster since a is a power of 2
    modulo = p & (a-1);
    if (modulo != 0) {
        // Taking the difference between the align and remainder
        // brings us to an aligned memory address
        p += a - modulo;
    }

    return p;
}

/*
 * arena_allocate
 *
 * Allocate `size` bytes from the arena, aligned to `align`.
 *
 * Alignment is applied to the absolute address (buffer base + offset), not
 * just the offset, so the returned pointer is correctly aligned regardless of
 * the buffer's own alignment. Padding bytes inserted for alignment are
 * consumed from the arena.
 *
 * The returned memory is not zeroed.
 *
 * Parameters:
 *   arena - Arena to allocate from.
 *   size  - Number of bytes requested.
 *   align - Required alignment in bytes. Must be a power of two.
 *
 * Returns: Pointer to the new allocation, or NULL if the arena does not have
 *          enough remaining space (the arena is left unchanged in that case).
 */
void *arena_allocate(Arena *arena, size_t size, size_t align) {
    // Set an offset to an aligned memory location
    uintptr_t curr_ptr = (uintptr_t)arena->buffer + arena->current_offset;
    uintptr_t offset = align_forward(curr_ptr, align);
    offset -= (uintptr_t)arena->buffer; // Change to relative offset

    // Check if the arena has enough memory to allocate
    if (offset+size <= arena->buffer_length) {
        // Set a pointer to where the new allocation begins
        void *ptr = &arena->buffer[offset];
        // Set the current offset to the end of the newly allocated memory
        arena->current_offset = offset+size;

        return ptr;
    }

    // If there's not enough memory to allocate, return NULL
    return NULL;
}

/*
 * arena_string_duplicate
 *
 * Same as `strdup`, except the copy is placed in an arena instead of on the
 * heap with `malloc`.
 *
 * Exactly `string_size` bytes are copied. If the result is meant to be a
 * C string, `string_size` must include the terminating null byte.
 *
 * Parameters:
 *   arena       - Arena to allocate the copy in.
 *   string      - Source bytes to copy.
 *   string_size - Number of bytes to copy.
 *
 * Returns: Pointer to the copy, or NULL if the arena is out of space.
 */
void *arena_string_duplicate(Arena *arena, char *string, size_t string_size) {
    void *string_ptr = arena_allocate(arena, string_size, DEFAULT_ALIGNMENT);
    if (string_ptr == NULL) return NULL;
    memcpy(string_ptr, string, string_size);

    return string_ptr;
}

/*
 * arena_string_concat
 *
 * Concatenate an array of null-terminated strings into a single new
 * null-terminated string stored in the arena.
 *
 * Parameters:
 *   arena         - Arena to allocate the result in.
 *   strings       - Array of null-terminated strings, in concatenation order.
 *   element_count - Number of entries in `strings`.
 *
 * Returns: Pointer to the concatenated string, or NULL if the arena is out of
 *          space.
 */
char *arena_string_concat(Arena *arena, char **strings, size_t element_count) {
    // Calculate the space needed for the concatenated string
    size_t string_len = 1; // Account for null
    for (size_t i = 0; i < element_count; i++) {
        string_len += strlen(strings[i]);
    }

    // Allocate the needed space for the concatenated string
    char *arena_string = arena_allocate(arena, string_len, DEFAULT_ALIGNMENT);
    if (arena_string == NULL) {
        return NULL;
    }

    // Assign the string's values to the arena
    char *current_ptr = arena_string;
    for (size_t i = 0; i < element_count; i++) {
        size_t len = strlen(strings[i]);
        memcpy(current_ptr, strings[i], len);
        current_ptr += len;
    }

    // Assign the null terminator
    *current_ptr = '\0';

    return arena_string;
}
