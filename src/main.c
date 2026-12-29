#include <dirent.h>
#include <string.h>

#include "../include/sync.h"

bool dir_exists(const char *file_path);
int dir_empty(const char *file_path);
void post_validation(Arena *arena, char *source_dirs[], size_t source_dirs_size, char *target_dir);

int main(void) {
    // Check if the target directory is a path to an external drive and if the drive is connected
    char *target_dir_base = "/Volumes/CRCSSD";
    if (strstr(target_dir_base, "/Volumes") != NULL) {
        if (!dir_exists(target_dir_base)) {
            printf("Target directory is an external drive that is not connected or does not exist. Please check your external drive's connection\n");
            return false;
        }
    }

    // Create a scratch arena and sync directories
    size_t arena_scratch_buffer_size = 4096;
    Arena arena = {0};
    _Alignas(DEFAULT_ALIGNMENT) unsigned char arena_scratch_buffer[arena_scratch_buffer_size];
    size_t arena_scratch_buffer_length = sizeof(arena_scratch_buffer) / sizeof(arena_scratch_buffer[0]);
    arena_init(&arena, arena_scratch_buffer, arena_scratch_buffer_length);

    // Define source directories
    char *source_dirs[] = {"/Users/christiancamp/Desktop",
                           "/Users/christiancamp/Documents",
                           "/Users/christiancamp/.config"};
    size_t source_dirs_size = sizeof(source_dirs) / sizeof(source_dirs[0]);

    // Create target directories based on source directory paths
    char *target_dirs[source_dirs_size];
    for (size_t i = 0; i < source_dirs_size; i++) {
        char *source_dir = source_dirs[i];
        char *slash = strrchr(source_dir, '/');
        char *name = slash ? slash + 1 : source_dir;
        char *target_dir_path = file_path_concatenate(&arena, target_dir_base, name);
        target_dirs[i] = target_dir_path;
    }

    // Ensure directories exists and sync individually
    for (size_t i = 0; i < source_dirs_size; i++) {
        if (!dir_exists(source_dirs[i])) {
            fprintf(stderr, "Error: Source directory `%s` does not exist\n", source_dirs[i]);
            return 1;
        }
        if (dir_empty(source_dirs[i]) != 0) {
            fprintf(stderr, "Error: Source `%s` is empty or unreadable\n", source_dirs[i]);
            return 1;
        }
        if (!dir_exists(target_dirs[i])) {
            if (mkdir(target_dirs[i], 0777) != 0 && errno != EEXIST) {
                fprintf(stderr, "Failed to create `%s`: %s\n", target_dirs[i], strerror(errno));
                return 1;
            }
        }
        printf("Syncing source `%s` and target `%s`\n", source_dirs[i], target_dirs[i]);
        dirs_sync(&arena, source_dirs[i], target_dirs[i], RECURSIVE);
    }

    post_validation(&arena, source_dirs, source_dirs_size, target_dir_base);

    arena.current_offset = 0;

    return 0;
}

bool dir_exists(const char *file_path) {
    struct stat st;
    if (stat(file_path, &st) == 0) {
        return S_ISDIR(st.st_mode);
    }
    if (errno == ENOENT || errno == ENOTDIR) {
        return false;
    }
    fprintf(stderr, "`dir_exists` error: %s: %s\n", file_path, strerror(errno));
    exit(EXIT_FAILURE);
}

// 1 = empty, 0 = not empty, -1 = error
// TODO: Rewrite this using `fts`, have it accept an FTSENT, and move it to `sync.c`
// There's no need to include an entire new library for something that can be done with
// a currently imported one (result of a quick AI implementation)
int dir_empty(const char *file_path) {
    DIR *directory = opendir(file_path);
    if (directory == NULL) {
        fprintf(stderr, "%s: %s\n", file_path, strerror(errno));
        return -1;
    }
    int result = 1;
    struct dirent *entry;
    errno = 0;
    while ((entry = readdir(directory)) != NULL) {
        if (strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0) {
            result = 0;
            break;
        }
    }
    if (entry == NULL && errno != 0) {
        fprintf(stderr, "%s: %s\n", file_path, strerror(errno));
        result = -1;
    }
    closedir(directory);
    return result;
}

/*
 * post_validation
 *
 * Final pass over the target base directory after all sources are synced.
 *
 * Builds a temporary local directory tree `tmp/` that contains one empty
 * subdirectory per source directory name, then runs a non-recursive
 * `dirs_sync` from `tmp/` to `target_dir`. Because `dirs_sync` removes
 * entries that exist in the target but not in the source, this deletes
 * anything at the top level of `target_dir` that does not correspond to one
 * of the synced source directories. The temporary tree is deleted afterward.
 *
 * Parameters:
 *   arena            - Scratch arena for building paths.
 *   source_dirs      - The source directories that were synced.
 *   source_dirs_size - Number of entries in `source_dirs`.
 *   target_dir       - The target base directory to validate.
 */
void post_validation(Arena *arena, char *source_dirs[], size_t source_dirs_size, char *target_dir) {
    printf("Validating output directories...\n");
    size_t arena_mark = arena->current_offset;
    char *tmp = "tmp";
    mkdir(tmp, 0777);
    for (size_t i = 0; i < source_dirs_size; i++) {
        char *source = source_dirs[i];
        char *slash = strrchr(source, '/');
        char *name = slash ? slash + 1 : source;
        char *path = file_path_concatenate(arena, tmp, name);
        if (mkdir(path, 0777) != 0) {
            perror(path);
        }
    }
    dirs_sync(arena, tmp, target_dir, NOT_RECURSIVE);
    dir_delete(tmp);
    printf("Directories successfully synced\n");
}
