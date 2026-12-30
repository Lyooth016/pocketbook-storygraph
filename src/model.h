#ifndef POCKETBOOK_STORYGRAPH_MODEL_H
#define POCKETBOOK_STORYGRAPH_MODEL_H

#include <stddef.h>

typedef enum {
    BOOK_TITLE,
    BOOK_AUTHORS,
    BOOK_CONTRIBUTORS,
    BOOK_ISBN_UID,
    BOOK_FORMAT,
    BOOK_READ_STATUS,
    BOOK_DATE_ADDED,
    BOOK_LAST_DATE_READ,
    BOOK_DATES_READ,
    BOOK_READ_COUNT,
    BOOK_MOODS,
    BOOK_PACE,
    BOOK_CHARACTER_OR_PLOT_DRIVEN,
    BOOK_STRONG_CHARACTER_DEVELOPMENT,
    BOOK_LOVEABLE_CHARACTERS,
    BOOK_DIVERSE_CHARACTERS,
    BOOK_FLAWED_CHARACTERS,
    BOOK_STAR_RATING,
    BOOK_REVIEW,
    BOOK_CONTENT_WARNINGS,
    BOOK_CONTENT_WARNING_DESCRIPTION,
    BOOK_TAGS,
    BOOK_OWNED,
    BOOK_LOCAL_PROGRESS,
    BOOK_LOCAL_MODIFIED,
    BOOK_PB_BOOK_ID,
    BOOK_PB_FILE_ID,
    BOOK_PB_PATH,
    BOOK_PB_FAST_HASH,
    BOOK_PB_POSITION_TS,
    BOOK_PB_COMPLETED,
    BOOK_FIELD_COUNT
} BookField;

typedef struct {
    char *values[BOOK_FIELD_COUNT];
} Book;

typedef struct {
    Book *books;
    size_t count;
    size_t capacity;
} Library;

void book_init(Book *book);
void book_free(Book *book);
int book_copy(Book *destination, const Book *source);
const char *book_get(const Book *book, BookField field);
int book_set(Book *book, BookField field, const char *value);
const char *book_field_header(BookField field);
int book_progress(const Book *book);
double book_rating(const Book *book);
int book_is_modified(const Book *book);
const char *book_status_shelf(const Book *book);
void book_current_date(char output[11]);
int book_set_progress(Book *book, int progress);
int book_cycle_status(Book *book);
int book_cycle_rating(Book *book);
int book_set_rating_quarters(Book *book, int quarter_steps);
int book_adjust_rating(Book *book, int quarter_steps);

void library_init(Library *library);
void library_free(Library *library);
int library_add(Library *library, const Book *book);
int library_clone(Library *destination, const Library *source);
int library_find(const Library *library, const Book *book, size_t *index);

#endif
