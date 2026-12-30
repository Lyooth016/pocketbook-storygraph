#ifndef POCKETBOOK_STORYGRAPH_CSV_H
#define POCKETBOOK_STORYGRAPH_CSV_H

#include <stddef.h>

typedef struct {
    char **cells;
    size_t count;
} CsvRow;

typedef struct {
    CsvRow *rows;
    size_t count;
    size_t capacity;
} CsvTable;

void csv_table_init(CsvTable *table);
void csv_table_free(CsvTable *table);
int csv_table_append(CsvTable *table, const char *const *cells, size_t count);
int csv_parse(const char *data, size_t length, CsvTable *table, char *error, size_t error_size);
int csv_parse_file(const char *path, CsvTable *table, char *error, size_t error_size);
int csv_write_file(const char *path, const CsvTable *table, char *error, size_t error_size);
int csv_write_file_crlf(const char *path, const CsvTable *table, char *error, size_t error_size);
const char *csv_cell(const CsvTable *table, size_t row, size_t column);
int csv_find_header(const CsvTable *table, const char *name);

#endif
