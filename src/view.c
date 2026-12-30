#include "view.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static const Library *sort_library;
static ViewSortMode sort_mode;

static const char *const sort_labels[VIEW_SORT_COUNT] = {
    "Latest added",
    "First added",
    "Title A-Z",
    "Rating best to worst",
    "Rating worst to best"
};

static int compare_text(const char *left, const char *right)
{
    while (*left != '\0' && *right != '\0') {
        int left_char = tolower((unsigned char)*left);
        int right_char = tolower((unsigned char)*right);
        if (left_char != right_char) {
            return left_char < right_char ? -1 : 1;
        }
        ++left;
        ++right;
    }
    if (*left == *right) {
        return 0;
    }
    return *left == '\0' ? -1 : 1;
}

static int contains_text(const char *text, const char *query)
{
    const char *start;
    if (*query == '\0') {
        return 1;
    }
    for (start = text; *start != '\0'; ++start) {
        const char *left = start;
        const char *right = query;
        while (*left != '\0' && *right != '\0' &&
               tolower((unsigned char)*left) == tolower((unsigned char)*right)) {
            ++left;
            ++right;
        }
        if (*right == '\0') {
            return 1;
        }
    }
    return 0;
}

static int blank_query(const char *query)
{
    if (query == NULL) {
        return 1;
    }
    while (*query != '\0') {
        if (!isspace((unsigned char)*query)) {
            return 0;
        }
        ++query;
    }
    return 1;
}

int book_matches_search(const Book *book, const char *query)
{
    if (blank_query(query)) {
        return 1;
    }
    return contains_text(book_get(book, BOOK_TITLE), query) ||
           contains_text(book_get(book, BOOK_AUTHORS), query) ||
           contains_text(book_get(book, BOOK_ISBN_UID), query);
}

static long date_value(const char *text)
{
    int parts[3] = {0, 0, 0};
    int part = 0;
    int digits = 0;
    while (*text != '\0') {
        if (isdigit((unsigned char)*text)) {
            if (part > 2 || digits == 4) {
                return 0;
            }
            parts[part] = parts[part] * 10 + (*text - '0');
            ++digits;
        } else if (*text == '/' || *text == '-') {
            if (digits == 0 || part >= 2) {
                return 0;
            }
            ++part;
            digits = 0;
        } else if (!isspace((unsigned char)*text)) {
            return 0;
        }
        ++text;
    }
    if (part != 2 || digits == 0 || parts[0] < 1 || parts[1] < 1 || parts[1] > 12 || parts[2] < 1 || parts[2] > 31) {
        return 0;
    }
    return (long)parts[0] * 10000 + (long)parts[1] * 100 + parts[2];
}

static int compare_dates(const Book *left, const Book *right, int descending)
{
    long left_date = date_value(book_get(left, BOOK_DATE_ADDED));
    long right_date = date_value(book_get(right, BOOK_DATE_ADDED));
    if (left_date == 0 || right_date == 0) {
        if (left_date == right_date) {
            return 0;
        }
        return left_date == 0 ? 1 : -1;
    }
    if (left_date == right_date) {
        return 0;
    }
    if (descending) {
        return left_date > right_date ? -1 : 1;
    }
    return left_date < right_date ? -1 : 1;
}

static int compare_indices(const void *left, const void *right)
{
    size_t left_index = *(const size_t *)left;
    size_t right_index = *(const size_t *)right;
    const Book *left_book = &sort_library->books[left_index];
    const Book *right_book = &sort_library->books[right_index];
    int result = 0;

    switch (sort_mode) {
    case VIEW_SORT_LATEST_ADDED:
        result = compare_dates(left_book, right_book, 1);
        break;
    case VIEW_SORT_FIRST_ADDED:
        result = compare_dates(left_book, right_book, 0);
        break;
    case VIEW_SORT_TITLE_ASCENDING:
        result = compare_text(book_get(left_book, BOOK_TITLE), book_get(right_book, BOOK_TITLE));
        break;
    case VIEW_SORT_RATING_DESCENDING:
    case VIEW_SORT_RATING_ASCENDING: {
        double left_rating = book_rating(left_book);
        double right_rating = book_rating(right_book);
        if (left_rating != right_rating) {
            if (sort_mode == VIEW_SORT_RATING_DESCENDING) {
                result = left_rating > right_rating ? -1 : 1;
            } else {
                result = left_rating < right_rating ? -1 : 1;
            }
        }
        break;
    }
    case VIEW_SORT_COUNT:
        break;
    }
    if (result == 0 && sort_mode != VIEW_SORT_TITLE_ASCENDING) {
        result = compare_text(book_get(left_book, BOOK_TITLE), book_get(right_book, BOOK_TITLE));
    }
    if (result == 0) {
        result = compare_text(book_get(left_book, BOOK_AUTHORS), book_get(right_book, BOOK_AUTHORS));
    }
    if (result == 0) {
        result = left_index < right_index ? -1 : left_index > right_index ? 1 : 0;
    }
    return result;
}

void library_view_init(LibraryView *view)
{
    view->indices = NULL;
    view->count = 0;
    view->capacity = 0;
}

void library_view_free(LibraryView *view)
{
    free(view->indices);
    library_view_init(view);
}

int library_view_rebuild(LibraryView *view, const Library *library, ViewSortMode mode, const char *query)
{
    size_t index;
    if (view->capacity < library->count) {
        size_t *indices = realloc(view->indices, library->count * sizeof(*indices));
        if (indices == NULL) {
            return -1;
        }
        view->indices = indices;
        view->capacity = library->count;
    }
    view->count = 0;
    for (index = 0; index < library->count; ++index) {
        if (book_matches_search(&library->books[index], query)) {
            view->indices[view->count++] = index;
        }
    }
    sort_library = library;
    sort_mode = mode;
    if (view->count > 1) {
        qsort(view->indices, view->count, sizeof(*view->indices), compare_indices);
    }
    return 0;
}

const char *view_sort_label(ViewSortMode mode)
{
    if ((int)mode < 0 || mode >= VIEW_SORT_COUNT) {
        return sort_labels[VIEW_SORT_LATEST_ADDED];
    }
    return sort_labels[mode];
}
