#include "csv.h"

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CSV_MAX_FILE_SIZE (16U * 1024U * 1024U)

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} Buffer;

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

static char *duplicate_string(const char *value)
{
    size_t length;
    char *copy;
    if (value == NULL) {
        value = "";
    }
    length = strlen(value);
    copy = malloc(length + 1);
    if (copy != NULL) {
        memcpy(copy, value, length + 1);
    }
    return copy;
}

static void row_init(CsvRow *row)
{
    row->cells = NULL;
    row->count = 0;
}

static void row_free(CsvRow *row)
{
    size_t index;
    for (index = 0; index < row->count; ++index) {
        free(row->cells[index]);
    }
    free(row->cells);
    row_init(row);
}

static int row_append_owned(CsvRow *row, char *value)
{
    char **cells = realloc(row->cells, (row->count + 1) * sizeof(*cells));
    if (cells == NULL) {
        return -1;
    }
    row->cells = cells;
    row->cells[row->count++] = value;
    return 0;
}

static int table_append_owned(CsvTable *table, CsvRow *row)
{
    CsvRow *rows;
    if (table->count == table->capacity) {
        size_t capacity = table->capacity == 0 ? 16 : table->capacity * 2;
        rows = realloc(table->rows, capacity * sizeof(*rows));
        if (rows == NULL) {
            return -1;
        }
        table->rows = rows;
        table->capacity = capacity;
    }
    table->rows[table->count++] = *row;
    row_init(row);
    return 0;
}

void csv_table_init(CsvTable *table)
{
    table->rows = NULL;
    table->count = 0;
    table->capacity = 0;
}

void csv_table_free(CsvTable *table)
{
    size_t index;
    for (index = 0; index < table->count; ++index) {
        row_free(&table->rows[index]);
    }
    free(table->rows);
    csv_table_init(table);
}

int csv_table_append(CsvTable *table, const char *const *cells, size_t count)
{
    CsvRow row;
    size_t index;
    row_init(&row);
    for (index = 0; index < count; ++index) {
        char *copy = duplicate_string(cells[index]);
        if (copy == NULL || row_append_owned(&row, copy) != 0) {
            free(copy);
            row_free(&row);
            return -1;
        }
    }
    if (table_append_owned(table, &row) != 0) {
        row_free(&row);
        return -1;
    }
    return 0;
}

static int buffer_reserve(Buffer *buffer, size_t needed)
{
    char *data;
    size_t capacity;
    if (needed <= buffer->capacity) {
        return 0;
    }
    capacity = buffer->capacity == 0 ? 64 : buffer->capacity;
    while (capacity < needed) {
        if (capacity > CSV_MAX_FILE_SIZE) {
            return -1;
        }
        capacity *= 2;
    }
    data = realloc(buffer->data, capacity);
    if (data == NULL) {
        return -1;
    }
    buffer->data = data;
    buffer->capacity = capacity;
    return 0;
}

static int buffer_append(Buffer *buffer, char value)
{
    if (buffer_reserve(buffer, buffer->length + 2) != 0) {
        return -1;
    }
    buffer->data[buffer->length++] = value;
    buffer->data[buffer->length] = '\0';
    return 0;
}

static char *buffer_take(Buffer *buffer)
{
    char *value;
    if (buffer_reserve(buffer, buffer->length + 1) != 0) {
        return NULL;
    }
    if (buffer->data == NULL) {
        return duplicate_string("");
    }
    buffer->data[buffer->length] = '\0';
    value = buffer->data;
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
    return value;
}

static int finish_field(CsvRow *row, Buffer *field)
{
    char *value = buffer_take(field);
    if (value == NULL) {
        return -1;
    }
    if (row_append_owned(row, value) != 0) {
        free(value);
        return -1;
    }
    return 0;
}

static int finish_row(CsvTable *table, CsvRow *row, Buffer *field, int *touched)
{
    int keep;
    if (finish_field(row, field) != 0) {
        return -1;
    }
    keep = *touched || row->count > 1 || row->cells[0][0] != '\0';
    if (keep) {
        if (table_append_owned(table, row) != 0) {
            return -1;
        }
    } else {
        row_free(row);
    }
    *touched = 0;
    return 0;
}

int csv_parse(const char *data, size_t length, CsvTable *table, char *error, size_t error_size)
{
    CsvTable parsed;
    CsvRow row;
    Buffer field = {0};
    size_t index = 0;
    int in_quotes = 0;
    int touched = 0;
    int result = -1;

    csv_table_init(&parsed);
    row_init(&row);
    if (length > CSV_MAX_FILE_SIZE) {
        set_error(error, error_size, "CSV file exceeds the 16 MiB limit");
        return -1;
    }
    if (length >= 3 && (unsigned char)data[0] == 0xef && (unsigned char)data[1] == 0xbb && (unsigned char)data[2] == 0xbf) {
        index = 3;
    }

    for (; index < length; ++index) {
        char value = data[index];
        if (in_quotes) {
            if (value == '"') {
                if (index + 1 < length && data[index + 1] == '"') {
                    ++index;
                    if (buffer_append(&field, '"') != 0) {
                        goto memory_error;
                    }
                } else {
                    in_quotes = 0;
                }
            } else if (buffer_append(&field, value) != 0) {
                goto memory_error;
            }
            touched = 1;
            continue;
        }

        if (value == '"' && field.length == 0) {
            in_quotes = 1;
            touched = 1;
        } else if (value == ',') {
            if (finish_field(&row, &field) != 0) {
                goto memory_error;
            }
            touched = 1;
        } else if (value == '\r' || value == '\n') {
            if (value == '\r' && index + 1 < length && data[index + 1] == '\n') {
                ++index;
            }
            if (finish_row(&parsed, &row, &field, &touched) != 0) {
                goto memory_error;
            }
        } else {
            if (buffer_append(&field, value) != 0) {
                goto memory_error;
            }
            if (!isspace((unsigned char)value)) {
                touched = 1;
            }
        }
    }

    if (in_quotes) {
        set_error(error, error_size, "CSV contains an unterminated quoted field");
        goto cleanup;
    }
    if (field.length > 0 || row.count > 0 || touched) {
        if (finish_row(&parsed, &row, &field, &touched) != 0) {
            goto memory_error;
        }
    }
    *table = parsed;
    csv_table_init(&parsed);
    result = 0;
    goto cleanup;

memory_error:
    set_error(error, error_size, "Out of memory while parsing CSV");
cleanup:
    free(field.data);
    row_free(&row);
    csv_table_free(&parsed);
    return result;
}

int csv_parse_file(const char *path, CsvTable *table, char *error, size_t error_size)
{
    FILE *file = fopen(path, "rb");
    char *data = NULL;
    long length;
    size_t read_count;
    int result;

    if (file == NULL) {
        set_error(error, error_size, "Cannot open %s: %s", path, strerror(errno));
        return -1;
    }
    if (fseek(file, 0, SEEK_END) != 0 || (length = ftell(file)) < 0 || fseek(file, 0, SEEK_SET) != 0) {
        set_error(error, error_size, "Cannot determine the size of %s", path);
        fclose(file);
        return -1;
    }
    if ((unsigned long)length > CSV_MAX_FILE_SIZE) {
        set_error(error, error_size, "CSV file exceeds the 16 MiB limit");
        fclose(file);
        return -1;
    }
    data = malloc((size_t)length + 1);
    if (data == NULL) {
        set_error(error, error_size, "Out of memory while reading %s", path);
        fclose(file);
        return -1;
    }
    read_count = fread(data, 1, (size_t)length, file);
    if (read_count != (size_t)length) {
        set_error(error, error_size, "Cannot read %s", path);
        free(data);
        fclose(file);
        return -1;
    }
    fclose(file);
    data[length] = '\0';
    result = csv_parse(data, (size_t)length, table, error, error_size);
    free(data);
    return result;
}

static int write_cell(FILE *file, const char *value)
{
    int quote = 0;
    const char *cursor;
    if (value == NULL) {
        value = "";
    }
    for (cursor = value; *cursor != '\0'; ++cursor) {
        if (*cursor == ',' || *cursor == '"' || *cursor == '\r' || *cursor == '\n') {
            quote = 1;
            break;
        }
    }
    if (isspace((unsigned char)value[0]) || (value[0] != '\0' && isspace((unsigned char)value[strlen(value) - 1]))) {
        quote = 1;
    }
    if (quote && fputc('"', file) == EOF) {
        return -1;
    }
    for (cursor = value; *cursor != '\0'; ++cursor) {
        if (*cursor == '"' && fputc('"', file) == EOF) {
            return -1;
        }
        if (fputc((unsigned char)*cursor, file) == EOF) {
            return -1;
        }
    }
    if (quote && fputc('"', file) == EOF) {
        return -1;
    }
    return 0;
}

static int write_file_with_ending(const char *path, const CsvTable *table, const char *line_ending,
                                  char *error, size_t error_size)
{
    FILE *file = fopen(path, "wb");
    size_t row_index;
    if (file == NULL) {
        set_error(error, error_size, "Cannot create %s: %s", path, strerror(errno));
        return -1;
    }
    for (row_index = 0; row_index < table->count; ++row_index) {
        const CsvRow *row = &table->rows[row_index];
        size_t column;
        for (column = 0; column < row->count; ++column) {
            if (column > 0 && fputc(',', file) == EOF) {
                goto write_error;
            }
            if (write_cell(file, row->cells[column]) != 0) {
                goto write_error;
            }
        }
        if (fputs(line_ending, file) == EOF) {
            goto write_error;
        }
    }
    if (fclose(file) != 0) {
        set_error(error, error_size, "Cannot finish writing %s: %s", path, strerror(errno));
        return -1;
    }
    return 0;

write_error:
    set_error(error, error_size, "Cannot write %s: %s", path, strerror(errno));
    fclose(file);
    return -1;
}

int csv_write_file(const char *path, const CsvTable *table, char *error, size_t error_size)
{
    return write_file_with_ending(path, table, "\n", error, error_size);
}

int csv_write_file_crlf(const char *path, const CsvTable *table, char *error, size_t error_size)
{
    return write_file_with_ending(path, table, "\r\n", error, error_size);
}

const char *csv_cell(const CsvTable *table, size_t row, size_t column)
{
    if (row >= table->count || column >= table->rows[row].count) {
        return "";
    }
    return table->rows[row].cells[column];
}

int csv_find_header(const CsvTable *table, const char *name)
{
    size_t column;
    if (table->count == 0) {
        return -1;
    }
    for (column = 0; column < table->rows[0].count; ++column) {
        if (strcmp(table->rows[0].cells[column], name) == 0) {
            return (int)column;
        }
    }
    return -1;
}
