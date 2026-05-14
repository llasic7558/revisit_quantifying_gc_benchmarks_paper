#include "pmd.h"

#include <dirent.h>
#include <limits.h>
#include <sys/stat.h>

static int has_java_suffix(const char *name)
{
    size_t len = strlen(name);
    return len >= 5 && strcmp(name + len - 5, ".java") == 0;
}

int file_list_add(FileList *list, JavaFile *file)
{
    JavaFile *tmp;
    int new_cap;

    if (list->count == list->capacity) {
        new_cap = list->capacity ? list->capacity * 2 : 32;
        tmp = TRACKED_REALLOC(list->files, (size_t) new_cap * sizeof(*tmp));
        if (!tmp)
            return 0;
        list->files = tmp;
        list->capacity = new_cap;
    }
    list->files[list->count++] = *file;
    return 1;
}

void file_list_free(FileList *list)
{
    int i;
    if (!list)
        return;
    for (i = 0; i < list->count; i++)
        java_file_free(&list->files[i]);
    TRACKED_FREE(list->files);
    memset(list, 0, sizeof(*list));
}

static const char *relative_path_from_root(const char *root_dir, const char *path)
{
    size_t root_len = strlen(root_dir);

    if (strncmp(root_dir, path, root_len) != 0)
        return path;
    if (path[root_len] == '/')
        return path + root_len + 1;
    if (path[root_len] == '\0')
        return path + root_len;
    return path;
}

static int scan_dir(const char *scan_dir_path, const char *display_root, FileList *out)
{
    DIR *dir;
    struct dirent *ent;

    dir = opendir(scan_dir_path);
    if (!dir)
        return 0;

    while ((ent = readdir(dir)) != NULL) {
        char path[PATH_MAX];
        struct stat st;

        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
            continue;

        if (snprintf(path, sizeof(path), "%s/%s", scan_dir_path, ent->d_name) >= (int) sizeof(path))
            continue;
        if (stat(path, &st) != 0)
            continue;

        if (S_ISDIR(st.st_mode)) {
            if (!scan_dir(path, display_root, out)) {
                closedir(dir);
                return 0;
            }
        } else if (S_ISREG(st.st_mode) && has_java_suffix(ent->d_name)) {
            JavaFile file;
            const char *display_path = relative_path_from_root(display_root, path);
            memset(&file, 0, sizeof(file));
            if (!java_file_load(path, display_path, 1, &file) || !file_list_add(out, &file)) {
                java_file_free(&file);
                closedir(dir);
                return 0;
            }
            wl_files_scanned++;
        }
    }

    closedir(dir);
    return 1;
}
int scan_java_files(const char *root_dir, FileList *out)
{
    memset(out, 0, sizeof(*out));
    return scan_dir(root_dir, root_dir, out);
}
