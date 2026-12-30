#define _POSIX_C_SOURCE 200809L
#include "model.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char *const field_headers[BOOK_FIELD_COUNT] = {
    "Title",
    "Authors",
    "Contributors",
    "ISBN/UID",
    "Format",
    "Read Status",
    "Date Added",
    "Last Date Read",
    "Dates Read",
    "Read Count",
    "Moods",
    "Pace",
    "Character- or Plot-Driven?",
    "Strong Character Development?",
    "Loveable Characters?",
    "Diverse Characters?",
    "Flawed Characters?",
    "Star Rating",
    "Review",
    "Content Warnings",
    "Content Warning Description",
    "Tags",
    "Owned?",
    "Local Progress",
    "Local Modified",
    "PocketBook Book ID",
    "PocketBook File ID",
    "PocketBook Path",
    "PocketBook Fast Hash",
    "PocketBook Position Timestamp",
    "PocketBook Completed"
};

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

static int text_equal(const char *left, const char *right)
{
    while (*left != '\0' && *right != '\0') {
        while (isspace((unsigned char)*left)) {
            ++left;
        }
        while (isspace((unsigned char)*right)) {
            ++right;
        }
        if (*left == '\0' || *right == '\0') {
            break;
        }
        if (tolower((unsigned char)*left) != tolower((unsigned char)*right)) {
            return 0;
        }
        ++left;
        ++right;
    }
    while (isspace((unsigned char)*left)) {
        ++left;
    }
    while (isspace((unsigned char)*right)) {
        ++right;
    }
    return *left == '\0' && *right == '\0';
}

int book_is_modified(const Book *book)
{
    return text_equal(book_get(book, BOOK_LOCAL_MODIFIED), "1") || text_equal(book_get(book, BOOK_LOCAL_MODIFIED), "true");
}

static int set_status(Book *book, const char *status)
{
    if (book_set(book, BOOK_READ_STATUS, status) != 0 || book_set(book, BOOK_LOCAL_MODIFIED, "1") != 0) {
        return -1;
    }
    return 0;
}

static int touch_read_date(Book *book)
{
    char date[11];
    book_current_date(date);
    return book_set(book, BOOK_LAST_DATE_READ, date);
}

void book_init(Book *book)
{
    memset(book, 0, sizeof(*book));
}

void book_free(Book *book)
{
    int field;
    for (field = 0; field < BOOK_FIELD_COUNT; ++field) {
        free(book->values[field]);
        book->values[field] = NULL;
    }
}

int book_copy(Book *destination, const Book *source)
{
    int field;
    book_init(destination);
    for (field = 0; field < BOOK_FIELD_COUNT; ++field) {
        if (book_set(destination, (BookField)field, book_get(source, (BookField)field)) != 0) {
            book_free(destination);
            return -1;
        }
    }
    return 0;
}

const char *book_get(const Book *book, BookField field)
{
    const char *value = book->values[field];
    return value == NULL ? "" : value;
}

int book_set(Book *book, BookField field, const char *value)
{
    char *copy = duplicate_string(value);
    if (copy == NULL) {
        return -1;
    }
    free(book->values[field]);
    book->values[field] = copy;
    return 0;
}

const char *book_field_header(BookField field)
{
    return field_headers[field];
}

int book_progress(const Book *book)
{
    char *end;
    long value = strtol(book_get(book, BOOK_LOCAL_PROGRESS), &end, 10);
    if (end == book_get(book, BOOK_LOCAL_PROGRESS) || value < 0) {
        return 0;
    }
    if (value > 100) {
        return 100;
    }
    return (int)value;
}

double book_rating(const Book *book)
{
    const char *value = book_get(book, BOOK_STAR_RATING);
    char *end;
    double rating = strtod(value, &end);
    if (end == value || rating < 0) {
        return 0;
    }
    return rating > 5 ? 5 : rating;
}

const char *book_status_shelf(const Book *book)
{
    const char *status = book_get(book, BOOK_READ_STATUS);
    if (text_equal(status, "read")) {
        return "read";
    }
    if (text_equal(status, "currently reading") || text_equal(status, "currently-reading") || text_equal(status, "reading")) {
        return "currently-reading";
    }
    if (text_equal(status, "did-not-finish") || text_equal(status, "did not finish") || text_equal(status, "dnf")) {
        return "did-not-finish";
    }
    return "to-read";
}

void book_current_date(char output[11])
{
    time_t now = time(NULL);
    struct tm local;
    if (localtime_r(&now, &local) == NULL || strftime(output, 11, "%Y/%m/%d", &local) == 0) {
        memcpy(output, "1970/01/01", 11);
    }
}

int book_set_progress(Book *book, int progress)
{
    char value[4];
    const char *shelf = book_status_shelf(book);
    if (progress < 0) {
        progress = 0;
    }
    if (progress > 100) {
        progress = 100;
    }
    snprintf(value, sizeof(value), "%d", progress);
    if (book_set(book, BOOK_LOCAL_PROGRESS, value) != 0) {
        return -1;
    }
    if (progress == 100) {
        if (set_status(book, "read") != 0 || touch_read_date(book) != 0) {
            return -1;
        }
        if (text_equal(book_get(book, BOOK_READ_COUNT), "0") || book_get(book, BOOK_READ_COUNT)[0] == '\0') {
            if (book_set(book, BOOK_READ_COUNT, "1") != 0) {
                return -1;
            }
        }
    } else {
        if (text_equal(shelf, "read") || (progress > 0 && text_equal(shelf, "to-read"))) {
            if (set_status(book, "currently-reading") != 0) {
                return -1;
            }
        } else if (book_set(book, BOOK_LOCAL_MODIFIED, "1") != 0) {
            return -1;
        }
        if (progress > 0 && touch_read_date(book) != 0) {
            return -1;
        }
    }
    return 0;
}

int book_cycle_status(Book *book)
{
    const char *current = book_status_shelf(book);
    const char *next = "currently-reading";
    if (text_equal(current, "currently-reading")) {
        next = "read";
    } else if (text_equal(current, "read")) {
        next = "did-not-finish";
    } else if (text_equal(current, "did-not-finish")) {
        next = "to-read";
    }
    if (set_status(book, next) != 0) {
        return -1;
    }
    if (text_equal(next, "read")) {
        if (book_set(book, BOOK_LOCAL_PROGRESS, "100") != 0 || touch_read_date(book) != 0 || book_set(book, BOOK_READ_COUNT, "1") != 0) {
            return -1;
        }
    } else if (text_equal(next, "to-read")) {
        if (book_set(book, BOOK_LOCAL_PROGRESS, "0") != 0) {
            return -1;
        }
    } else if (text_equal(next, "currently-reading") && book_progress(book) == 100) {
        if (book_set(book, BOOK_LOCAL_PROGRESS, "0") != 0) {
            return -1;
        }
    }
    return 0;
}

int book_cycle_rating(Book *book)
{
    double current = book_rating(book);
    int next = (int)current + 1;
    char value[12];
    if (next > 5) {
        next = 0;
    }
    snprintf(value, sizeof(value), "%d", next);
    if (book_set(book, BOOK_STAR_RATING, value) != 0) {
        return -1;
    }
    return book_set(book, BOOK_LOCAL_MODIFIED, "1");
}

int book_set_rating_quarters(Book *book, int quarter_steps)
{
    char value[12];
    char *end;
    if (quarter_steps < 0) {
        quarter_steps = 0;
    }
    if (quarter_steps > 20) {
        quarter_steps = 20;
    }
    snprintf(value, sizeof(value), "%d.%02d", quarter_steps / 4, (quarter_steps % 4) * 25);
    end = value + strlen(value) - 1;
    while (end > value && *end == '0') {
        *end-- = '\0';
    }
    if (end > value && *end == '.') {
        *end = '\0';
    }
    if (book_set(book, BOOK_STAR_RATING, value) != 0) {
        return -1;
    }
    return book_set(book, BOOK_LOCAL_MODIFIED, "1");
}

int book_adjust_rating(Book *book, int quarter_steps)
{
    int current = (int)(book_rating(book) * 4 + 0.5);
    return book_set_rating_quarters(book, current + quarter_steps);
}

void library_init(Library *library)
{
    library->books = NULL;
    library->count = 0;
    library->capacity = 0;
}

void library_free(Library *library)
{
    size_t index;
    for (index = 0; index < library->count; ++index) {
        book_free(&library->books[index]);
    }
    free(library->books);
    library_init(library);
}

int library_add(Library *library, const Book *book)
{
    Book copy;
    if (library->count == library->capacity) {
        size_t capacity = library->capacity == 0 ? 16 : library->capacity * 2;
        Book *books = realloc(library->books, capacity * sizeof(*books));
        if (books == NULL) {
            return -1;
        }
        library->books = books;
        library->capacity = capacity;
    }
    if (book_copy(&copy, book) != 0) {
        return -1;
    }
    library->books[library->count++] = copy;
    return 0;
}

int library_clone(Library *destination, const Library *source)
{
    size_t index;
    library_init(destination);
    for (index = 0; index < source->count; ++index) {
        if (library_add(destination, &source->books[index]) != 0) {
            library_free(destination);
            return -1;
        }
    }
    return 0;
}

int library_find(const Library *library, const Book *book, size_t *index)
{
    size_t candidate;
    const char *isbn = book_get(book, BOOK_ISBN_UID);
    for (candidate = 0; candidate < library->count; ++candidate) {
        const Book *existing = &library->books[candidate];
        const char *existing_isbn = book_get(existing, BOOK_ISBN_UID);
        if (isbn[0] != '\0' && existing_isbn[0] != '\0') {
            if (text_equal(isbn, existing_isbn)) {
                *index = candidate;
                return 1;
            }
            continue;
        }
        if (text_equal(book_get(book, BOOK_TITLE), book_get(existing, BOOK_TITLE)) &&
            text_equal(book_get(book, BOOK_AUTHORS), book_get(existing, BOOK_AUTHORS))) {
            *index = candidate;
            return 1;
        }
    }
    return 0;
}
