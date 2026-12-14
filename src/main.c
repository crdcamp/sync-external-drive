#include <dirent.h>
#include <fts.h>
#include <string.h>

#include "../include/arena.h"
#include "../include/sync.h"

bool dir_exists(const char *file_path);
int dir_empty(const char *file_path);
void post_validation(Arena *arena, char *source_dirs[], size_t source_dirs_size, char *target_dir);

int main(void) {
    char *target_dir_base = "/Volumes/CRCSSD";
    // Check if the target directory is a path to an external drive and if the drive is connected
    if (strstr(target_dir_base, "/Volumes") != NULL) {
        if (!dir_exists(target_dir_base)) {
            printf("Target directory is an external drive that is not connected or does not exist. Please check your external drive's connection\n");
            return false;
        }
    }

    // Create a scratch arena and sync directories
    size_t arena_scratch_buffer_size = PATH_MAX*4;
    Arena arena = {0};
    _Alignas(DEFAULT_ALIGNMENT) unsigned char arena_scratch_buffer[arena_scratch_buffer_size];
    size_t arena_scratch_buffer_length = sizeof(arena_scratch_buffer) / sizeof(arena_scratch_buffer[0]);
    arena_init(&arena, arena_scratch_buffer, arena_scratch_buffer_length);

    // Define source and target directories
    char *source_dirs[] = {"/Users/christiancamp/Desktop", "/Users/christiancamp/Documents", "/Users/christiancamp/.config"};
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

    // Ensure directories exists and sync directories individually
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
        dirs_sync_rw(&arena, source_dirs[i], target_dirs[i], RECURSIVE);
    }

    post_validation(&arena, source_dirs, source_dirs_size, "/Volumes/CRCSSD");
    printf("Directories successfully synced\n");

    arena.current_offset = 0;

    return 0;
}

bool dir_exists(const char *file_path) {
    struct stat st;
    if (stat(file_path, &st) == 0) {
        return true;
    }
    if (errno == ENOENT || errno == ENOTDIR) {
        return false;
    }
    fprintf(stderr, "`dir_exists` error: %s: %s\n", file_path, strerror(errno));
    exit(EXIT_FAILURE);
}

// 1 = empty, 0 = not empty, -1 = error
int dir_empty(const char *file_path) {
    DIR *directory = opendir(file_path);
    if (directory == NULL) {
        fprintf(stderr, "%s: %s\n", file_path, strerror(errno));
        return -1;
    }
    int result = 1;
    struct dirent *entry;
    while ((entry = readdir(directory)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        result = 0;
        break;
    }
    closedir(directory);
    return result;
}

// Clean up the root of the target directory
// Had to effectively copy and paste most of `dirs_sync` since
// its use of recursion doesn't make it reusable here and implementing flags for recursion is more of a hassle than this approach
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
    dirs_sync_rw(arena, tmp, target_dir, NOT_RECURSIVE);
}
