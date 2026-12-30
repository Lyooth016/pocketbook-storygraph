#define _POSIX_C_SOURCE 200809L
#include "storage.h"

#include "csv.h"
#include "storygraph.h"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static void set_error(char *error, size_t size, const char *format, ...)
{
    va_list arguments;
    if (error == NULL || size == 0) {
        return;
    }
    va_start(arguments, format);
    vsnprintf(error, size, format, arguments);
    va_end(arguments);
}

static int ensure_parent(const char *path, char *error, size_t error_size)
{
    char *copy = strdup(path);
    char *cursor;
    if (copy == NULL) {
        set_error(error, error_size, "Out of memory while creating the storage path");
        return -1;
    }
    for (cursor = copy + 1; *cursor != '\0'; ++cursor) {
        if (*cursor == '/') {
            *cursor = '\0';
            if (mkdir(copy, 0775) != 0 && errno != EEXIST) {
                set_error(error, error_size, "Cannot create directory %s: %s", copy, strerror(errno));
                free(copy);
                return -1;
            }
            *cursor = '/';
        }
    }
    free(copy);
    return 0;
}

int storage_load(const char *path, Library *library, char *error, size_t error_size)
{
    FILE *file = fopen(path, "rb");
    CsvTable table;
    int result;
    if (file == NULL) {
        if (errno == ENOENT) {
            return 0;
        }
        set_error(error, error_size, "Cannot open %s: %s", path, strerror(errno));
        return -1;
    }
    fclose(file);
    csv_table_init(&table);
    if (csv_parse_file(path, &table, error, error_size) != 0) {
        csv_table_free(&table);
        return -1;
    }
    result = storygraph_load_backup(library, &table, error, error_size);
    csv_table_free(&table);
    return result;
}

int storage_save(const char *path, const Library *library, char *error, size_t error_size)
{
    CsvTable table;
    char *temporary;
    size_t length = strlen(path);
    int result = -1;
    if (ensure_parent(path, error, error_size) != 0) {
        return -1;
    }
    temporary = malloc(length + 5);
    if (temporary == NULL) {
        set_error(error, error_size, "Out of memory while creating the temporary storage path");
        return -1;
    }
    memcpy(temporary, path, length);
    memcpy(temporary + length, ".tmp", 5);
    csv_table_init(&table);
    if (storygraph_export_backup(library, &table, error, error_size) != 0) {
        goto cleanup;
    }
    if (csv_write_file(temporary, &table, error, error_size) != 0) {
        goto cleanup;
    }
    if (rename(temporary, path) != 0) {
        set_error(error, error_size, "Cannot replace %s: %s", path, strerror(errno));
        goto cleanup;
    }
    result = 0;

cleanup:
    if (result != 0) {
        remove(temporary);
    }
    csv_table_free(&table);
    free(temporary);
    return result;
}
