#ifndef POCKETBOOK_STORYGRAPH_ADAPTER_H
#define POCKETBOOK_STORYGRAPH_ADAPTER_H

#include "csv.h"
#include "model.h"

typedef struct {
    size_t added;
    size_t updated;
    size_t skipped;
} StorygraphImportResult;

int storygraph_import(Library *library, const CsvTable *table, StorygraphImportResult *result, char *error, size_t error_size);
int storygraph_export_import(const Library *library, CsvTable *table, char *error, size_t error_size);
int storygraph_export_backup(const Library *library, CsvTable *table, char *error, size_t error_size);
int storygraph_load_backup(Library *library, const CsvTable *table, char *error, size_t error_size);

#endif
