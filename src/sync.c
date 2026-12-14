#include "../include/sync.h"
#include "../include/arena.h"
#include <fts.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

// Pass to `fts_open()` to sort files alphabetically
int by_name(const FTSENT **a, const FTSENT **b) {
    return strcmp((*a)->fts_name, (*b)->fts_name);
}

// Create a NULL-terminated list of children files/directories for a given directory.
FTSENT *children_get_list(FTS *handle) {
    errno = 0;
    FTSENT *list_head = fts_read(handle);
    // If `fts_info` returns as FTS_DNR, FTS_ERR or FTS_NS, that will set the external `errno`
    if (errno != 0) {
        printf("Error: %s\n", strerror(errno));
        exit(EXIT_FAILURE);
    }
    FTSENT *children_list = fts_children(handle, 0);
    if (errno != 0) {
        printf("Error: %s\n", strerror(errno));
        exit(EXIT_FAILURE);
    }

    return children_list;
}

// Skip file to avoid compatibility issues and wasted processing
static const char *const skip_files[] = {
    // macOS
    ".DS_Store", ".Spotlight-V100", ".fseventsd", ".Trashes", ".localized",
    ".TemporaryItems", ".DocumentRevisions-V100", ".AppleDouble",
    ".LSOverride", ".apdisk", ".VolumeIcon.icns",
    ".com.apple.timemachine.donotpresent",
    "__MACOSX",
    "Icon\r",
    // Linux
    "lost+found", ".directory",
};
static const size_t skip_files_size = sizeof(skip_files) / sizeof(skip_files[0]);
FTSENT *files_skip(FTSENT *entry) {
    while (entry != NULL) {
        bool skip = false;
        // Exact-name matches
        for (size_t i = 0; i < skip_files_size; i++) {
            if (strcmp(entry->fts_name, skip_files[i]) == 0) {
                skip = true;
                break;
            }
        }
        // AppleDouble files (._*)
        // This likely isn't the best solution to this problem...
        if (!skip && entry->fts_name[0] == '.' && entry->fts_name[1] == '_') {
            skip = true;
        }
        if (!skip) break;
        //printf("Apple file `%s` found. Skipping\n\n", entry->fts_name);
        entry = entry->fts_link;
    }
    return entry;
}

// Determine file type and return it's indication as a single integer
// Still need a better way to determine if it's an empty and populated directory
enum File_Types {IS_DIR, IS_FILE, IS_UNKNOWN};
int file_type(FTSENT *entry) {
    int type;
    // This should be a switch statement
    if (entry != NULL) {
        if ((entry->fts_info == FTS_D) && (entry->fts_statp->st_size > 0)) type = IS_DIR; // Directory with data in it
        else if ((entry->fts_info == FTS_F) || (entry->fts_info == FTS_SL) ||
                ((entry->fts_info == FTS_D) && (entry->fts_statp->st_size == 0))) type = IS_FILE; // File, symlink, or empty directory
    }
    else type = IS_UNKNOWN; // Unrecognized type
    return type;
}

/*
Provide a scratch arena, base path, and file name to concatenate
the base path and file name to create a full path using the scratch arena.
It is recommended to reset the scratch arena after the file path is no longer needed.
*/
char *file_path_concatenate(Arena *arena, char *base_path, char *file_name) {
    char *file_name_array[3] = {base_path, "/", file_name};
    char *file_path = arena_string_concat(arena, file_name_array, 3);

    return file_path;
}
// Copy a single file
void file_copy(const char *source, const char *target) {
    if (copyfile(source, target, NULL, COPYFILE_DATA | COPYFILE_STAT | COPYFILE_NOFOLLOW) != 0) {
        printf("Error: %s\n", strerror(errno));
        exit(EXIT_FAILURE);
    }
    return;
}
// Delete a single file
void file_delete(char *file_path) {
    if (remove(file_path) != 0) {
        printf("`file_delete` error: %s\n", strerror(errno));
        exit(EXIT_FAILURE);
    }
    return;
}
// Recursively copy a directory and all of its contents. Overwrites if names are the same
void dir_copy(const char *source, const char *target) {
    if (copyfile(source, target, NULL, COPYFILE_DATA | COPYFILE_STAT | COPYFILE_RECURSIVE | COPYFILE_NOFOLLOW) != 0) {
        printf("`dir_copy` error: %s\n", strerror(errno));
        exit(EXIT_FAILURE);
    }
    return;
}
// Recursively delete a directory and all of its contents
void dir_delete(char *file_path) {
    char *paths[2] = {file_path, NULL};
    FTS *handle = fts_open(paths, FTS_PHYSICAL | FTS_NOCHDIR, NULL);
    if (handle == NULL) {
        printf("`dir_delete` error: %s\n", strerror(errno));
        exit(EXIT_FAILURE);
    }

    FTSENT *entry;
    // Note: `fts_read` automatically recurses through the entire directory
    while ((entry = fts_read(handle)) != NULL) {
        // Skip directories to empty them before attempting to delete them,
        // since `remove` only works on empty directories
        // `fts_read` will recurse back to the empty directories and handle them
        if (entry->fts_info == FTS_D) continue;
        if (entry->fts_info == FTS_DNR || entry->fts_info == FTS_ERR || entry->fts_info == FTS_NS) {
            fprintf(stderr, "dir_delete error: %s: %s\n", entry->fts_path, strerror(entry->fts_errno));
            exit(EXIT_FAILURE);
        }
        if (remove(entry->fts_path) != 0) {
            if (errno == ENOENT) continue; // Already removed
            printf("`dir_delete` error: %s: %s\n", entry->fts_path, strerror(errno));
            exit(EXIT_FAILURE);
        }
    }
    fts_close(handle);
}
// Exit the function if an unrecognized file type is encountered
void file_unhandled_type(FTSENT *source, FTSENT *target) {
    printf("Source: %s/%s\n", source->fts_path, source->fts_name);
    printf("Target name: %s/%s\n", target->fts_path, target->fts_name);
    printf("ERROR: UNHANDLED TYPE: (s info=%s, t info=%s)\n",
            FTS_INFO_NAME(source->fts_info),
            FTS_INFO_NAME(target->fts_info));
    exit(EXIT_FAILURE);
}

void dirs_sync(Arena *arena, char *source_dir, char *target_dir) {
    if (source_dir == NULL || target_dir == NULL) {
        return;
    }

    const size_t arena_mark = arena->current_offset;

    char *source_dir_fts[] = {source_dir, NULL};
    char *target_dir_fts[] = {target_dir, NULL};

    FTS *source_handle = fts_open(source_dir_fts, FTS_PHYSICAL, by_name);
    if (source_handle == NULL) {
        fts_close(source_handle);
        return;
    }

    FTS *target_handle = fts_open(target_dir_fts, FTS_PHYSICAL, by_name);
    if (target_handle == NULL)  {
        fts_close(target_handle);
        return;
    }

    FTSENT *source_children = children_get_list(source_handle);
    FTSENT *target_children = children_get_list(target_handle);

    FTSENT *s = source_children;
    FTSENT *t = target_children;
    while (s != NULL || t != NULL) {
        arena->current_offset = arena_mark;
        s = files_skip(s);
        t = files_skip(t);

        // If `t` is NULL, that means all the remaining source files are not in the target directory
        // So, we copy the remaining files in the current source directory to the target directory, and advance only `s`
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

        // If `s` is NULL, that means all the remaining target files are not in the source directory
        // So, we delete the remaining files in the current target directory, and advance only `t`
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
            int str_compare = strcmp(s->fts_name, t->fts_name);
            char *source_path = file_path_concatenate(arena, s->fts_path, s->fts_name);
            char *target_path = file_path_concatenate(arena, t->fts_path, t->fts_name);
            char *target_path_copy = file_path_concatenate(arena, t->fts_path, s->fts_name);

            int s_type = file_type(s);
            int t_type = file_type(t);

            // WE CHECK:
            // The file type
            // File name
            // The edit time

            // If the source's parent is the same as the current target file,
            // and the source and target are directories with matching names,
            // recurse both into the next directory
            if (str_compare == 0) {
                // and both are directories with data in them...
                // This should be an equal == sign
                if ((s_type == 1) && (t_type == 1)) {
                    // We only want to recurse into directories that have matching names
                    // Otherwise... it wouldn't make any sense to recurse!
                    dirs_sync(arena, source_path, target_path);
                    s = s->fts_link;
                    t = t->fts_link;
                    continue;
                }
                // If it's a file, symlink, or empty directory
                // (considering merging all of these types into one identifier)
                else if ((s_type == 2) || (s_type == 3)) {
                    // ...and they have the same edit time, skip
                    // This could easily just be a != case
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
            // If `str_compare` < 0, that means the file is in the source, and not the target
            // So, we copy the source to the target and advance only `s`
            if (str_compare < 0) {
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
            // If `str_compare` > 0, that means the file is in the target, and not the source
            // So, we delete the target file and advance only `t`
            if (str_compare > 0) {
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
            }
            else file_unhandled_type(s, t);
        }
    }
    fts_close(source_handle);
    fts_close(target_handle);
    arena->current_offset = arena_mark;
}

/////////////
///REWRITE///
/////////////
void dirs_sync_rw(Arena *arena, char *source_dir, char *target_dir) {
    if (source_dir == NULL || target_dir == NULL) {
        return;
    }

    const size_t arena_mark = arena->current_offset;

    char *source_dir_fts[] = {source_dir, NULL};
    char *target_dir_fts[] = {target_dir, NULL};

    FTS *source_handle = fts_open(source_dir_fts, FTS_PHYSICAL, by_name);
    if (source_handle == NULL) {
        fts_close(source_handle);
        return;
    }

    FTS *target_handle = fts_open(target_dir_fts, FTS_PHYSICAL, by_name);
    if (target_handle == NULL)  {
        fts_close(target_handle);
        return;
    }

    FTSENT *source_children = children_get_list(source_handle);
    FTSENT *target_children = children_get_list(target_handle);

    FTSENT *s = source_children;
    FTSENT *t = target_children;
    while (s != NULL || t != NULL) {
        arena->current_offset = arena_mark;

        s = files_skip(s);
        t = files_skip(t);

        int s_type = file_type(s);
        int t_type = file_type(t);
        if ((s_type == IS_UNKNOWN) || (t_type == IS_UNKNOWN)) {
            // TODO: Replace this function with an actual error
            file_unhandled_type(s, t);
        }

        // Incorrect error handling. Really need to convert the logic into a logical table!
        int str_compare;
        if ((s != NULL) && (t != NULL)) str_compare = strcmp(s->fts_name, t->fts_name);

        // If the names are the same, we either recurse into the matching directories
        // or overwrite the source into the target (assuming they have different edit times - this will eventually handle file rename checks as well)
        if (str_compare == 0) {
            char *source_path = file_path_concatenate(arena, s->fts_path, s->fts_name);
            switch (s_type) {
                case IS_DIR: {
                    char *target_path = file_path_concatenate(arena, t->fts_path, t->fts_name);
                    dirs_sync_rw(arena, source_path, target_path);
                    s = s->fts_link;
                    t = t->fts_link;
                    break;
                }
                case IS_FILE: {
                    char *target_path_copy = file_path_concatenate(arena, target_dir, s->fts_name);
                    if (s->fts_statp->st_mtime != t->fts_statp->st_mtime) file_copy(source_path, target_path_copy);
                    s = s->fts_link;
                    t = t->fts_link;
                    break;
                }
            }
            continue;
        }
        // If `str_compare < 0`, that means that the file is in the source, but not in the target
        else if (str_compare < 0) {
            char *source_path = file_path_concatenate(arena, s->fts_path, s->fts_name);
            char *target_path_copy = file_path_concatenate(arena, target_dir, s->fts_name);
            switch (s_type) {
                case IS_DIR: {
                    dir_copy(source_path, target_path_copy);
                    s = s->fts_link;
                    break;
                }
                case IS_FILE: {
                    file_copy(source_path, target_path_copy);
                    s = s->fts_link;
                    break;
                }
            }
            continue;
        }
        // If `str_compare > 0`, that means that the file is in the target, but not in the source
        else if (str_compare > 0) {
            char *target_path = file_path_concatenate(arena, t->fts_path, t->fts_name);
            switch (t_type) {
                case IS_DIR: {
                    dir_delete(target_path);
                    t = t->fts_link;
                    break;
                }
                case IS_FILE: {
                    file_delete(target_path);
                    t = t->fts_link;
                    break;
                }
            }
            continue;
        }
    }
    fts_close(source_handle);
    fts_close(target_handle);
    arena->current_offset = arena_mark;
}
