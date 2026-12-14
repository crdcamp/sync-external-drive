#include <dirent.h>
#include <fts.h>
#include <string.h>

#include "../include/arena.h"
#include "../include/sync.h"

bool directory_exists(const char *file_path);
int directory_empty(const char *file_path);
void post_validation(Arena *arena, char *source_dirs[], size_t source_dirs_size, char *target_dir);

int main(void) {
    char *target_dir_base = "/Volumes/CRCSSD";
    // Check if the target directory is a path to an external drive and if the drive is connected
    if (strstr(target_dir_base, "/Volumes") != NULL) {
        if (!directory_exists(target_dir_base)) {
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
        if (!directory_exists(source_dirs[i])) {
            fprintf(stderr, "Error: Source directory `%s` does not exist\n", source_dirs[i]);
            return 1;
        }
        if (directory_empty(source_dirs[i]) != 0) {
            fprintf(stderr, "Error: Source `%s` is empty or unreadable\n", source_dirs[i]);
            return 1;
        }
        if (!directory_exists(target_dirs[i])) {
            if (mkdir(target_dirs[i], 0777) != 0 && errno != EEXIST) {
                fprintf(stderr, "Failed to create `%s`: %s\n", target_dirs[i], strerror(errno));
                return 1;
            }
        }
        printf("Syncing source `%s` and target `%s`\n", source_dirs[i], target_dirs[i]);
        dirs_sync_rw(&arena, source_dirs[i], target_dirs[i]);
    }

    post_validation(&arena, source_dirs, source_dirs_size, "/Volumes/CRCSSD");
    printf("Directories successfully synced\n");

    arena.current_offset = 0;

    return 0;
}

bool directory_exists(const char *file_path) {
    struct stat st;
    if (stat(file_path, &st) == 0) {
        return true;
    }
    if (errno == ENOENT || errno == ENOTDIR) {
        return false;
    }
    fprintf(stderr, "`directory_exists` error: %s: %s\n", file_path, strerror(errno));
    exit(EXIT_FAILURE);
}

// 1 = empty, 0 = not empty, -1 = error
int directory_empty(const char *file_path) {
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

    // Create a list of the source root files
    char *tmp_fts[] = {tmp, NULL};
    FTS *tmp_handle = fts_open(tmp_fts, FTS_PHYSICAL, by_name);
    FTSENT *tmp_dir_children = children_get_list(tmp_handle);

    // Create a list of the target root files
    char *target_root_fts[] = {target_dir, NULL};
    FTS *target_root_handle = fts_open(target_root_fts, FTS_PHYSICAL, by_name);
    FTSENT *target_root_children = children_get_list(target_root_handle);

    // Mimic the file deletion/creation found in `sync.c` to delete files from `t` that are not found in `s`
    FTSENT *s = tmp_dir_children;
    FTSENT *t = target_root_children;
    while (s != NULL || t != NULL) {
        arena->current_offset = arena_mark;
        t = files_skip(t);

        if (t == NULL) {
            while (s != NULL) {
                arena->current_offset = arena_mark;
                s = files_skip(s);
                if (s == NULL) break;

                int s_type = file_type(s);
                char *source_path_copy = file_path_concatenate(arena, s->fts_path, s->fts_name);
                char *target_path_copy = file_path_concatenate(arena, target_dir, s->fts_name);

                // If it's a populated directory
                if (s_type == 1) {
                    // printf("Source copy path:    %s\n", source_path_copy);
                    // printf("Target copy path:    %s\n\n", target_path_copy);
                    dir_copy(source_path_copy, target_path_copy);
                }
                // If it's a file, symlink, or empty directory
                else if ((s_type == 2) || (s_type == 3)) {
                    // printf("Copying source file: %s\n", source_path_copy);
                    // printf("Into target file:    %s\n\n", target_path_copy);
                    file_copy(source_path_copy, target_path_copy);
                }
                else file_unhandled_type(s, t);

                s = s->fts_link;
            }
        }

        if (s == NULL) {
            while (t != NULL) {
                arena->current_offset = arena_mark;
                t = files_skip(t);
                if (t == NULL) break;

                int t_type = file_type(t);
                char *target_path_delete = file_path_concatenate(arena, t->fts_path, t->fts_name);

                // If it's a populated directory
                if (t_type == 1) {
                    // printf("Deleting target directory: %s\n\n", target_path_delete);
                    dir_delete(target_path_delete);
                }
                // If it's a file, symlink, or empty directory
                else if ((t_type == 2) || (t_type == 3)) {
                    // printf("Deleting target file: %s\n\n", target_path_delete);
                    file_delete(target_path_delete);
                }
                else file_unhandled_type(s, t);

                t = t->fts_link;
            }
        }

        // Otherwise, `s` and `t` are not NULL and we can use string comparisons
        else {
            int string_comparison = strcmp(s->fts_name, t->fts_name);
            char *source_path = file_path_concatenate(arena, s->fts_path, s->fts_name);
            char *target_path = file_path_concatenate(arena, t->fts_path, t->fts_name);
            char *target_path_copy = file_path_concatenate(arena, t->fts_path, s->fts_name);

            int s_type = file_type(s);
            int t_type = file_type(t);

            // If the source's parent is the same as the current target file,
            // and the source and target are directories with matching names,
            // recurse both into the next directory
            if (string_comparison == 0) {
                // and both are directories with data in them...
                if ((s_type == 1) && (t_type == 1)) {
                    s = s->fts_link;
                    t = t->fts_link;
                    continue;
                }
                // If it's a file, symlink, or empty directory
                // (considering merging all of these types into one identifier)
                else if ((s_type == 2) || (s_type == 3)) {
                    // ...and they have the same edit time, skip
                    if (s->fts_statp->st_mtime == t->fts_statp->st_mtime) {
                        // printf("Source: %s\n", source_path);
                        // printf("Target: %s\n", target_path);
                        // printf("Have the same edit time. Moving both pointers forward\n\n");
                        s = s->fts_link;
                        t = t->fts_link;
                        continue;
                    }
                    // Otherwise, overwrite the source to the target, regardless of edit time
                    else {
                        // printf("Source: %s\n", source_path);
                        // printf("Target: %s\n", target_path);
                        // printf("Have different edit times. Overwriting source to target\n\n");
                        file_copy(source_path, target_path_copy);
                        s = s->fts_link;
                        t = t->fts_link;
                        continue;
                    }
                }
                else file_unhandled_type(s, t);
            }

            // TODO: Add a check for changes in file names to this branch
            // If `string_comparison` < 0, that means the file is in the source, and not the target
            // So, we copy the source to the target and advance only `s`
            if (string_comparison < 0) {
                // If it's a directory with data in it
                if (s_type == 1) {
                    // printf("Source: %s/%s\n", s->fts_path, s->fts_name);
                    // printf("Target: %s/%s\n", t->fts_path, t->fts_name);
                    // printf("The source file is not in the target directory. Copying source to target\n\n");
                    dir_copy(source_path, target_path_copy);
                    s = s->fts_link;
                    continue;
                }
                else if ((s_type == 2) || (s_type == 3)) {
                    // printf("Source: %s/%s\n", s->fts_path, s->fts_name);
                    // printf("Target: %s/%s\n", t->fts_path, t->fts_name);
                    // printf("The source file is not in the target directory. Copying source to target\n\n");
                    file_copy(source_path, target_path_copy);
                    s = s->fts_link;
                    continue;
                }
                else file_unhandled_type(s, t);
            }

            // TODO: Add a check for changes in file names to this branch
            // If `string_comparison` > 0, that means the file is in the target, and not the source
            // So, we delete the target file and advance only `t`
            if (string_comparison > 0) {
                if (t_type == 1) {
                    // printf("Source: %s/%s\n", s->fts_path, s->fts_name);
                    // printf("Target: %s/%s\n", t->fts_path, t->fts_name);
                    // printf("The target file is not in the source directory. Deleting target\n\n");
                    dir_delete(target_path);
                    t = t->fts_link;
                    continue;
                }
                else if ((t_type == 2) || (t_type == 3)) {
                    // printf("Source: %s/%s\n", s->fts_path, s->fts_name);
                    // printf("Target: %s/%s\n", t->fts_path, t->fts_name);
                    // printf("The target file is not in the source directory. Deleting target\n\n");
                    file_delete(target_path);
                    t = t->fts_link;
                    continue;
                }
                else file_unhandled_type(s, t);
            }
        }
    }
    fts_close(tmp_handle);
    fts_close(target_root_handle);
    dir_delete("tmp");
    arena->current_offset = arena_mark;
}
