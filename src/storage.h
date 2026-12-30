#ifndef POCKETBOOK_STORYGRAPH_STORAGE_H
#define POCKETBOOK_STORYGRAPH_STORAGE_H

#include "model.h"

#include <stddef.h>

int storage_load(const char *path, Library *library, char *error, size_t error_size);
int storage_save(const char *path, const Library *library, char *error, size_t error_size);

#endif
