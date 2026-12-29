#include <fts.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../include/sync.h"
#include "../include/arena.h"

/*
 * by_name
 *
 * Comparison function passed to `fts_open()` so entries are traversed in
 * alphabetical order by name. Both directory listings being sorted the same
 * way is what lets `dirs_sync` compare them in lockstep.
 */
// Pass to `fts_open()` to sort files alphabetically
int by_name(const FTSENT **a, const FTSENT **b) {
    return strcmp((*a)->fts_name, (*b)->fts_name);
}

/*
 * children_get_list
 *
 * Return a NULL-terminated linked list (via `fts_link`) of the entries
 * directly inside the directory that `handle` was opened on.
 *
 * `fts_read` is called once first to advance onto the root directory entry,
 * then `fts_children` returns the root's immediate children.
 *
 * Any error (detected through `errno`) prints a message and terminates the
 * program with EXIT_FAILURE.
 *
 * Parameters:
 *   handle - An open FTS handle whose root is the directory to list.
 *
 * Returns: Head of the children list, or NULL if the directory has no
 *          children.
 */
// TODO: Delete this function and implement director into `dirs_sync()`
FTSENT *children_get_list(FTS *handle) {
    errno = 0;
    FTSENT *list_head = fts_read(handle);
    // If `fts_info` returns as FTS_DNR, FTS_ERR, or FTS_NS, that will set the external `errno`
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

/*
 * Names of files and directories that are never synced. These are
 * OS-generated metadata/housekeeping entries that are unnecessary to copy
 * and can cause compatibility problems on other filesystems.
 */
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

/*
 * file_type
 *
 * Classify an FTS entry as one of the type constants used by `dirs_sync`.
 *
 *   IS_DIR     - A directory (FTS_D) with a non-zero `st_size`.
 *   IS_FILE    - A regular file (FTS_F), a symlink (FTS_SL), or a directory
 *                whose `st_size` is 0 (an "empty" directory, treated as a
 *                plain item so it is copied/deleted as a single unit rather
 *                than recursed into).
 *   IS_UNKNOWN - A non-NULL entry of any other kind (e.g. FTS_DEFAULT,
 *                FTS_SLNONE, FTS_DNR, FTS_NS, FTS_ERR).
 *   IS_NULL    - `entry` is NULL (no entry, e.g. a list that has been
 *                exhausted).
 *
 * Every path assigns a value, so the result is always one of the four
 * constants above.
 *
 * Parameters:
 *   entry - FTS entry to classify (may be NULL).
 *
 * Returns: One of IS_DIR, IS_FILE, IS_UNKNOWN, or IS_NULL.
 */
int file_type(FTSENT *entry) {
    int entry_info;
    int type;
    if (entry != NULL) {
        entry_info = entry->fts_info;
        off_t entry_size = entry->fts_statp->st_size;

        if ((entry_info == FTS_D) && (entry_size > 0)) type = IS_DIR; // Directory with data in it
        // TODO: Find a better way to ensure an empty directory (in progress)
        else if ((entry_info == FTS_F) || (entry_info == FTS_SL) ||
                ((entry_info == FTS_D) && (entry_size == 0))) type = IS_FILE; // File, symlink, or empty directory (empty directories are treated as files)
        else type = IS_UNKNOWN;
    }
    else type = IS_NULL;

    return type;
}

/*
Provide a scratch arena, base path, and file name to concatenate
the base path and file name to create a full path using the scratch arena.
It is recommended to reset the scratch arena after the file path is no longer needed.

Parameters:
  arena     - Scratch arena the resulting path is allocated in.
  base_path - Directory portion of the path.
  file_name - File or directory name to append.

Returns: A new string "<base_path>/<file_name>" in the arena, or NULL if the
         arena is out of space.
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

// A lazy way to print error information for unknown files
void unknown_file_print(FTSENT *s, FTSENT *t) {
    if (s != NULL && t != NULL) {
    printf("ERROR: UNHANDLED TYPE: (s info=%s, t info=%s)\n",
            FTS_INFO_NAME(s->fts_info),
            FTS_INFO_NAME(t->fts_info));
    printf("Source: %s/%s\n", s->fts_path, s->fts_name);
    printf("Target: %s/%s\n", t->fts_path, t->fts_name);
    }
    if (s != NULL && t == NULL) {
        printf("ERROR: UNHANDLED TYPE: (s info=%s, t info=NULL)\n",
                FTS_INFO_NAME(s->fts_info));
    }
    if (s == NULL && t != NULL) {
        printf("ERROR: UNHANDLED TYPE: (t info=%s, s info=NULL)\n",
                FTS_INFO_NAME(t->fts_info));
    }
}

// This is AI generated documentation and seems excessively descriptive...
/*
 * dirs_sync
 *
 * Synchronize `target_dir` so that it mirrors `source_dir`.
 *
 * Both directories are opened with `fts` (sorted by name, symlinks not
 * followed) and their immediate children are walked in lockstep, like the
 * merge step of a merge sort. At each step, after skipping ignored entries
 * (see `files_skip`), each side is classified with `file_type` and the names
 * of the current source entry `s` and target entry `t` are compared:
 *
 *   - Names equal:      The item exists on both sides.
 *                         Directory: recurse via `dirs_sync` (only when
 *                                    `flags == RECURSIVE`).
 *                         File:      re-copy the source over the target if
 *                                    their modification times differ.
 *                       Both lists advance.
 *   - Source < target:  The item exists only in the source. Copy it to the
 *                       target (`dir_copy` for directories, `file_copy` for
 *                       files). Only the source list advances.
 *   - Source > target:  The item exists only in the target. Delete it
 *                       (`dir_delete` for directories, `file_delete` for
 *                       files). Only the target list advances.
 *
 * When one list is exhausted, the remaining entries of the other are handled
 * by the same rules (copied if only the source has entries left, deleted if
 * only the target does).
 *
 * If either current entry is of a type `file_type` cannot classify
 * (IS_UNKNOWN), a diagnostic is printed (including the entry info and, when
 * both entries exist, their paths) and the program exits with EXIT_FAILURE.
 *
 * Paths are built in the scratch arena. The arena offset is restored at the
 * start of each loop iteration and again on return, so this function leaves
 * the arena as it found it.
 *
 * Returns early without syncing if `flags` is not RECURSIVE or NOT_RECURSIVE
 * (an error message is printed), if `source_dir` or `target_dir` is NULL, or
 * if either directory cannot be opened with `fts_open`.
 *
 * Parameters:
 *   arena      - Scratch arena for path strings.
 *   source_dir - Directory to copy from.
 *   target_dir - Directory to make match the source.
 *   flags      - RECURSIVE to descend into matching subdirectories, or
 *                NOT_RECURSIVE to only process the top level. Defaults
 *                to RECURSIVE.
 */
void dirs_sync(Arena *arena, char *source_dir, char *target_dir, int flags) {
    // Temporary/weak error handling for no-flag cases
    if (flags != RECURSIVE && flags != NOT_RECURSIVE) {
        printf("dirs_sync() error: No flags were provided\n");
        return;
    }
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

        if ((s == NULL) && (t == NULL)) break;

        // TODO: Consider putting all of the information that's being constantly referenced into a bigger struct
        // This would involve either a pre-allocated size for the source and target names or a pointer or a pointer to the arena
        // (likely want to go with a pointer to the arena here)

        // Here's an idea of what the struct would look like:
        // typedef struct {
        //     int s_type;
        //     int t_type;
        // } File_Types;
        // You might want to consider making the char pointers into
        // predefined size though. Note that this would largely defeat the purpose of the arena
        // typedef struct {
        //     char s_path[PATH_MAX];
        //     char t_path[PATH_MAX];
        //     char t_path_copy[PATH_MAX];
        // } File_Paths;

        int str_compare;
        int s_type;
        int t_type;
        if ((t != NULL) && (s != NULL)){
            s_type = file_type(s);
            t_type = file_type(t);
            str_compare = strcmp(s->fts_name, t->fts_name);
        }
        else if (s == NULL) {
            s_type = IS_NULL;
            t_type = file_type(t);
            str_compare = 1;
        }
        else if (t == NULL) {
            s_type = file_type(s);
            t_type = IS_NULL;
            str_compare = -1;
        }

        // TODO: Much later on, when the operations are preloaded, convert unrecognized files into
        // warnings instead of exiting the function

        // If the names are the same, we either recurse into the matching directories
        // or overwrite the source into the target (assuming they have different edit times)
        if (str_compare == 0) {
            char *source_path = file_path_concatenate(arena, s->fts_path, s->fts_name);
            switch (s_type) {
                case IS_DIR: {
                    char *target_path = file_path_concatenate(arena, t->fts_path, t->fts_name);
                    if (flags == RECURSIVE) dirs_sync(arena, source_path, target_path, RECURSIVE);
                    break;
                }
                case IS_FILE: {
                    char *target_path_copy = file_path_concatenate(arena, target_dir, s->fts_name);
                    if (s->fts_statp->st_mtime != t->fts_statp->st_mtime) file_copy(source_path, target_path_copy);
                    break;
                }
                default: {
                    unknown_file_print(s, t);
                    exit(EXIT_FAILURE);
                }
            }
            s = s->fts_link;
            t = t->fts_link;
            continue;
        }
        // If `str_compare < 0`, that means the file is in the source, but not in the target
        else if (str_compare < 0) {
            char *source_path = file_path_concatenate(arena, s->fts_path, s->fts_name);
            char *target_path_copy = file_path_concatenate(arena, target_dir, s->fts_name);
            switch (s_type) {
                case IS_DIR: {
                    dir_copy(source_path, target_path_copy);
                    break;
                }
                case IS_FILE: {
                    file_copy(source_path, target_path_copy);
                    break;
                }
                default: {
                    unknown_file_print(s, t);
                    exit(EXIT_FAILURE);
                }
            }
            s = s->fts_link;
            continue;
        }
        // If `str_compare > 0`, that means the file is in the target, but not in the source
        else if (str_compare > 0) {
            char *target_path = file_path_concatenate(arena, t->fts_path, t->fts_name);
            switch (t_type) {
                case IS_DIR: {
                    dir_delete(target_path);
                    break;
                }
                case IS_FILE: {
                    file_delete(target_path);
                    break;
                }
                default: {
                    unknown_file_print(s, t);
                    exit(EXIT_FAILURE);
                }
            }
            t = t->fts_link;
            continue;
        }
    }
    fts_close(source_handle);
    fts_close(target_handle);
    arena->current_offset = arena_mark;
}
