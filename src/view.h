#ifndef POCKETBOOK_STORYGRAPH_VIEW_H
#define POCKETBOOK_STORYGRAPH_VIEW_H

#include "model.h"

#include <stddef.h>

typedef enum {
    VIEW_SORT_LATEST_ADDED,
    VIEW_SORT_FIRST_ADDED,
    VIEW_SORT_TITLE_ASCENDING,
    VIEW_SORT_RATING_DESCENDING,
    VIEW_SORT_RATING_ASCENDING,
    VIEW_SORT_COUNT
} ViewSortMode;

typedef struct {
    size_t *indices;
    size_t count;
    size_t capacity;
} LibraryView;

void library_view_init(LibraryView *view);
void library_view_free(LibraryView *view);
int library_view_rebuild(LibraryView *view, const Library *library, ViewSortMode mode, const char *query);
int book_matches_search(const Book *book, const char *query);
const char *view_sort_label(ViewSortMode mode);

#endif
