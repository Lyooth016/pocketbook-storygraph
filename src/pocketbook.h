#ifndef POCKETBOOK_STORYGRAPH_POCKETBOOK_H
#define POCKETBOOK_STORYGRAPH_POCKETBOOK_H

#include "model.h"

#include <stddef.h>

#define POCKETBOOK_EXPLORER_DB "/mnt/ext1/system/explorer-3/explorer-3.db"
#define POCKETBOOK_NO_MATCH ((size_t)-1)

typedef struct {
    long long id;
    long long file_id;
    long long date_added;
    long long current_page;
    long long page_count;
    long long open_time;
    long long position_ts;
    long long completed_ts;
    int completed;
    int has_settings;
    char *title;
    char *authors;
    char *series;
    char *isbn;
    char *format;
    char *path;
    char *fast_hash;
} PocketBookBook;

typedef struct {
    PocketBookBook *books;
    size_t count;
    size_t capacity;
} PocketBookLibrary;

typedef struct {
    size_t *local_to_pb;
    size_t *added;
    size_t *updated;
    size_t *missing;
    size_t added_count;
    size_t updated_count;
    size_t missing_count;
    size_t local_count;
    size_t pb_count;
} PocketBookSyncPlan;

void pocketbook_library_init(PocketBookLibrary *library);
void pocketbook_library_free(PocketBookLibrary *library);
int pocketbook_library_load(const char *path, PocketBookLibrary *library, char *error, size_t error_size);
int pocketbook_book_progress(const PocketBookBook *book);

void pocketbook_sync_plan_init(PocketBookSyncPlan *plan);
void pocketbook_sync_plan_free(PocketBookSyncPlan *plan);
int pocketbook_sync_plan_build(const Library *local, const PocketBookLibrary *pocketbook,
                               PocketBookSyncPlan *plan, char *error, size_t error_size);
int pocketbook_sync_apply(Library *local, const PocketBookLibrary *pocketbook,
                          const PocketBookSyncPlan *plan, const unsigned char *delete_missing,
                          char *error, size_t error_size);

#endif
