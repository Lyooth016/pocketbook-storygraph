#include "model.h"
#include "view.h"

#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "Check failed at %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        return 1; \
    } \
} while (0)

static int add_book(Library *library, const char *title, const char *authors, const char *isbn, const char *rating, const char *date)
{
    Book book;
    int result = 0;
    book_init(&book);
    if (book_set(&book, BOOK_TITLE, title) != 0 ||
        book_set(&book, BOOK_AUTHORS, authors) != 0 ||
        book_set(&book, BOOK_ISBN_UID, isbn) != 0 ||
        book_set(&book, BOOK_STAR_RATING, rating) != 0 ||
        book_set(&book, BOOK_DATE_ADDED, date) != 0) {
        result = -1;
    } else {
        result = library_add(library, &book);
    }
    book_free(&book);
    return result;
}

static int expect_order(const LibraryView *view, const Library *library, const char *const *titles, size_t count)
{
    size_t index;
    CHECK(view->count == count);
    for (index = 0; index < count; ++index) {
        const Book *book = &library->books[view->indices[index]];
        CHECK(strcmp(book_get(book, BOOK_TITLE), titles[index]) == 0);
    }
    return 0;
}

int main(void)
{
    Library library;
    LibraryView view;
    static const char *const latest[] = {"beta", "Epsilon", "Alpha", "Delta", "Gamma"};
    static const char *const first[] = {"Delta", "Alpha", "beta", "Epsilon", "Gamma"};
    static const char *const titles[] = {"Alpha", "beta", "Delta", "Epsilon", "Gamma"};
    static const char *const best[] = {"beta", "Epsilon", "Delta", "Alpha", "Gamma"};
    static const char *const worst[] = {"Gamma", "Alpha", "Delta", "beta", "Epsilon"};
    static const char *const author_matches[] = {"beta", "Delta"};
    static const char *const title_match[] = {"Alpha"};
    static const char *const isbn_match[] = {"Epsilon"};

    library_init(&library);
    library_view_init(&view);
    CHECK(add_book(&library, "Alpha", "Zed", "111", "2", "2024/01/01") == 0);
    CHECK(add_book(&library, "beta", "Amy", "222", "5", "2025-05-01") == 0);
    CHECK(add_book(&library, "Gamma", "Bob", "333", "0", "") == 0);
    CHECK(add_book(&library, "Delta", "amy smith", "444", "4.25", "2023/12/31") == 0);
    CHECK(add_book(&library, "Epsilon", "Bob", "978-0-13-110362-7", "5", "2025/05/01") == 0);

    CHECK(library_view_rebuild(&view, &library, VIEW_SORT_LATEST_ADDED, "") == 0);
    CHECK(expect_order(&view, &library, latest, 5) == 0);
    CHECK(library_view_rebuild(&view, &library, VIEW_SORT_FIRST_ADDED, "") == 0);
    CHECK(expect_order(&view, &library, first, 5) == 0);
    CHECK(library_view_rebuild(&view, &library, VIEW_SORT_TITLE_ASCENDING, "") == 0);
    CHECK(expect_order(&view, &library, titles, 5) == 0);
    CHECK(library_view_rebuild(&view, &library, VIEW_SORT_RATING_DESCENDING, "") == 0);
    CHECK(expect_order(&view, &library, best, 5) == 0);
    CHECK(library_view_rebuild(&view, &library, VIEW_SORT_RATING_ASCENDING, "") == 0);
    CHECK(expect_order(&view, &library, worst, 5) == 0);

    CHECK(library_view_rebuild(&view, &library, VIEW_SORT_TITLE_ASCENDING, "AMY") == 0);
    CHECK(expect_order(&view, &library, author_matches, 2) == 0);
    CHECK(library_view_rebuild(&view, &library, VIEW_SORT_TITLE_ASCENDING, "alp") == 0);
    CHECK(expect_order(&view, &library, title_match, 1) == 0);
    CHECK(library_view_rebuild(&view, &library, VIEW_SORT_TITLE_ASCENDING, "110362") == 0);
    CHECK(expect_order(&view, &library, isbn_match, 1) == 0);
    CHECK(library_view_rebuild(&view, &library, VIEW_SORT_TITLE_ASCENDING, "missing") == 0);
    CHECK(view.count == 0);
    CHECK(library_view_rebuild(&view, &library, VIEW_SORT_TITLE_ASCENDING, "   ") == 0);
    CHECK(view.count == 5);
    CHECK(strcmp(view_sort_label(VIEW_SORT_LATEST_ADDED), "Latest added") == 0);
    CHECK(strcmp(view_sort_label(VIEW_SORT_RATING_ASCENDING), "Rating worst to best") == 0);

    library_view_free(&view);
    library_free(&library);
    puts("All view tests passed");
    return 0;
}
