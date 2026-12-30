#include "storygraph.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
    size_t length = strlen(value);
    char *copy = malloc(length + 1);
    if (copy != NULL) {
        memcpy(copy, value, length + 1);
    }
    return copy;
}

static char *duplicate_range(const char *start, size_t length)
{
    char *copy;
    while (length > 0 && isspace((unsigned char)*start)) {
        ++start;
        --length;
    }
    while (length > 0 && isspace((unsigned char)start[length - 1])) {
        --length;
    }
    copy = malloc(length + 1);
    if (copy != NULL) {
        memcpy(copy, start, length);
        copy[length] = '\0';
    }
    return copy;
}

static int is_blank(const char *value)
{
    while (*value != '\0') {
        if (!isspace((unsigned char)*value)) {
            return 0;
        }
        ++value;
    }
    return 1;
}

static int text_equal(const char *left, const char *right)
{
    while (*left != '\0' && *right != '\0') {
        if (tolower((unsigned char)*left) != tolower((unsigned char)*right)) {
            return 0;
        }
        ++left;
        ++right;
    }
    return *left == *right;
}

static char *clean_text(const char *value)
{
    size_t length = strlen(value);
    char *cleaned = malloc(length + 1);
    size_t input = 0;
    size_t output = 0;
    if (cleaned == NULL) {
        return NULL;
    }
    while (value[input] != '\0') {
        if (strncmp(value + input, "&amp;", 5) == 0) {
            cleaned[output++] = '&';
            input += 5;
        } else if (strncmp(value + input, "&lt;", 4) == 0) {
            cleaned[output++] = '<';
            input += 4;
        } else if (strncmp(value + input, "&gt;", 4) == 0) {
            cleaned[output++] = '>';
            input += 4;
        } else if (strncmp(value + input, "&quot;", 6) == 0) {
            cleaned[output++] = '"';
            input += 6;
        } else if (strncmp(value + input, "&apos;", 6) == 0 || strncmp(value + input, "&#39;", 5) == 0) {
            cleaned[output++] = '\'';
            input += value[input + 1] == '#' ? 5 : 6;
        } else {
            cleaned[output++] = value[input++];
        }
    }
    cleaned[output] = '\0';
    return cleaned;
}

static int set_clean(Book *book, BookField field, const char *value)
{
    char *cleaned = clean_text(value);
    int result;
    if (cleaned == NULL) {
        return -1;
    }
    result = book_set(book, field, cleaned);
    free(cleaned);
    return result;
}

static int set_defaults(Book *book)
{
    char date[11];
    const char *shelf = book_status_shelf(book);
    if (is_blank(book_get(book, BOOK_DATE_ADDED))) {
        book_current_date(date);
        if (book_set(book, BOOK_DATE_ADDED, date) != 0) {
            return -1;
        }
    }
    if (is_blank(book_get(book, BOOK_STAR_RATING)) && book_set(book, BOOK_STAR_RATING, "0") != 0) {
        return -1;
    }
    if (is_blank(book_get(book, BOOK_READ_COUNT))) {
        if (book_set(book, BOOK_READ_COUNT, text_equal(shelf, "read") ? "1" : "0") != 0) {
            return -1;
        }
    }
    if (is_blank(book_get(book, BOOK_LOCAL_PROGRESS))) {
        if (book_set(book, BOOK_LOCAL_PROGRESS, text_equal(shelf, "read") ? "100" : "0") != 0) {
            return -1;
        }
    }
    if (is_blank(book_get(book, BOOK_LOCAL_MODIFIED)) && book_set(book, BOOK_LOCAL_MODIFIED, "0") != 0) {
        return -1;
    }
    return 0;
}

static int preserve_field(Book *destination, const Book *source, BookField field)
{
    return book_set(destination, field, book_get(source, field));
}

int storygraph_import(Library *library, const CsvTable *table, StorygraphImportResult *result, char *error, size_t error_size)
{
    int columns[BOOK_FIELD_COUNT];
    int field;
    size_t row_index;

    result->added = 0;
    result->updated = 0;
    result->skipped = 0;
    for (field = 0; field < BOOK_FIELD_COUNT; ++field) {
        columns[field] = -1;
    }
    if (table->count == 0) {
        set_error(error, error_size, "The CSV file is empty");
        return -1;
    }
    for (field = 0; field <= BOOK_OWNED; ++field) {
        columns[field] = csv_find_header(table, book_field_header((BookField)field));
    }
    if (columns[BOOK_TITLE] < 0 || columns[BOOK_AUTHORS] < 0 || columns[BOOK_READ_STATUS] < 0) {
        set_error(error, error_size, "StoryGraph CSV requires Title, Authors, and Read Status headers");
        return -1;
    }

    for (row_index = 1; row_index < table->count; ++row_index) {
        Book imported;
        size_t existing_index = 0;
        book_init(&imported);
        for (field = 0; field <= BOOK_OWNED; ++field) {
            if (columns[field] >= 0 && set_clean(&imported, (BookField)field, csv_cell(table, row_index, (size_t)columns[field])) != 0) {
                goto memory_error;
            }
        }
        if (is_blank(book_get(&imported, BOOK_TITLE))) {
            ++result->skipped;
            book_free(&imported);
            continue;
        }
        if (set_defaults(&imported) != 0) {
            goto memory_error;
        }
        if (library_find(library, &imported, &existing_index)) {
            Book *existing = &library->books[existing_index];
            static const BookField pocketbook_fields[] = {
                BOOK_PB_BOOK_ID,
                BOOK_PB_FILE_ID,
                BOOK_PB_PATH,
                BOOK_PB_FAST_HASH,
                BOOK_PB_POSITION_TS,
                BOOK_PB_COMPLETED
            };
            size_t pocketbook_index;
            for (pocketbook_index = 0;
                 pocketbook_index < sizeof(pocketbook_fields) / sizeof(pocketbook_fields[0]);
                 ++pocketbook_index) {
                if (preserve_field(&imported, existing, pocketbook_fields[pocketbook_index]) != 0) {
                    goto memory_error;
                }
            }
            if (book_is_modified(existing)) {
                static const BookField preserved[] = {
                    BOOK_READ_STATUS,
                    BOOK_LAST_DATE_READ,
                    BOOK_DATES_READ,
                    BOOK_READ_COUNT,
                    BOOK_STAR_RATING,
                    BOOK_REVIEW,
                    BOOK_LOCAL_PROGRESS,
                    BOOK_LOCAL_MODIFIED
                };
                size_t index;
                for (index = 0; index < sizeof(preserved) / sizeof(preserved[0]); ++index) {
                    if (preserve_field(&imported, existing, preserved[index]) != 0) {
                        goto memory_error;
                    }
                }
            }
            book_free(existing);
            *existing = imported;
            book_init(&imported);
            ++result->updated;
        } else {
            if (library_add(library, &imported) != 0) {
                goto memory_error;
            }
            ++result->added;
        }
        book_free(&imported);
        continue;

memory_error:
        book_free(&imported);
        set_error(error, error_size, "Out of memory while importing row %lu", (unsigned long)(row_index + 1));
        return -1;
    }
    return 0;
}

static int split_authors(const char *authors, char **first, char **additional)
{
    const char *comma = strchr(authors, ',');
    if (comma == NULL) {
        *first = duplicate_string(authors);
        *additional = duplicate_string("");
    } else {
        *first = duplicate_range(authors, (size_t)(comma - authors));
        *additional = duplicate_range(comma + 1, strlen(comma + 1));
    }
    if (*first != NULL && is_blank(*first)) {
        free(*first);
        *first = duplicate_string("Unknown");
    }
    if (*first == NULL || *additional == NULL) {
        free(*first);
        free(*additional);
        *first = NULL;
        *additional = NULL;
        return -1;
    }
    return 0;
}

static char *normalize_isbn(const char *value)
{
    size_t length = strlen(value);
    char *normalized = malloc(length + 1);
    size_t input;
    size_t output = 0;
    if (normalized == NULL) {
        return NULL;
    }
    for (input = 0; input < length; ++input) {
        if (value[input] != '-' && !isspace((unsigned char)value[input])) {
            normalized[output++] = value[input];
        }
    }
    normalized[output] = '\0';
    return normalized;
}

static int isbn10_valid(const char *value)
{
    int sum = 0;
    int index;
    if (strlen(value) != 10) {
        return 0;
    }
    for (index = 0; index < 10; ++index) {
        int digit;
        if (isdigit((unsigned char)value[index])) {
            digit = value[index] - '0';
        } else if (index == 9 && (value[index] == 'X' || value[index] == 'x')) {
            digit = 10;
        } else {
            return 0;
        }
        sum += digit * (10 - index);
    }
    return sum % 11 == 0;
}

static int isbn13_valid(const char *value)
{
    int sum = 0;
    int index;
    if (strlen(value) != 13) {
        return 0;
    }
    for (index = 0; index < 13; ++index) {
        if (!isdigit((unsigned char)value[index])) {
            return 0;
        }
        sum += (value[index] - '0') * (index % 2 == 0 ? 1 : 3);
    }
    return sum % 10 == 0;
}

static void format_date(const char *value, int use_today, char output[32])
{
    size_t index;
    if (is_blank(value) && use_today) {
        book_current_date(output);
        return;
    }
    snprintf(output, 32, "%s", value);
    for (index = 0; output[index] != '\0'; ++index) {
        if (output[index] == '-') {
            output[index] = '/';
        }
    }
}

static int owned_copy(const Book *book)
{
    const char *owned = book_get(book, BOOK_OWNED);
    return text_equal(owned, "1") || text_equal(owned, "true") || text_equal(owned, "yes") || text_equal(owned, "owned");
}

int storygraph_export_import(const Library *library, CsvTable *table, char *error, size_t error_size)
{
    static const char *const headers[] = {
        "Book Id",
        "Title",
        "Author",
        "Author l-f",
        "Additional Authors",
        "ISBN",
        "ISBN13",
        "My Rating",
        "Average Rating",
        "Publisher",
        "Binding",
        "Number of Pages",
        "Year Published",
        "Original Publication Year",
        "Date Read",
        "Date Added",
        "Bookshelves",
        "Bookshelves with positions",
        "Exclusive Shelf",
        "My Review",
        "Spoiler",
        "Private Notes",
        "Read Count",
        "Owned Copies"
    };
    size_t row_index;
    if (csv_table_append(table, headers, sizeof(headers) / sizeof(headers[0])) != 0) {
        goto memory_error;
    }
    for (row_index = 0; row_index < library->count; ++row_index) {
        const Book *book = &library->books[row_index];
        char *first_author = NULL;
        char *additional_authors = NULL;
        char *isbn = NULL;
        const char *isbn10 = "";
        const char *isbn13 = "";
        const char *rating = book_get(book, BOOK_STAR_RATING);
        const char *read_count = book_get(book, BOOK_READ_COUNT);
        const char *shelf = book_status_shelf(book);
        char date_read[32];
        char date_added[32];
        const char *cells[24];

        if (split_authors(book_get(book, BOOK_AUTHORS), &first_author, &additional_authors) != 0) {
            goto memory_error;
        }
        isbn = normalize_isbn(book_get(book, BOOK_ISBN_UID));
        if (isbn == NULL) {
            free(first_author);
            free(additional_authors);
            goto memory_error;
        }
        if (isbn10_valid(isbn)) {
            isbn10 = isbn;
        } else if (isbn13_valid(isbn)) {
            isbn13 = isbn;
        }
        if (is_blank(rating)) {
            rating = "0";
        }
        if (is_blank(read_count)) {
            read_count = text_equal(shelf, "read") ? "1" : "0";
        }
        if (text_equal(shelf, "read")) {
            format_date(book_get(book, BOOK_LAST_DATE_READ), 0, date_read);
        } else {
            date_read[0] = '\0';
        }
        format_date(book_get(book, BOOK_DATE_ADDED), 1, date_added);

        cells[0] = "";
        cells[1] = book_get(book, BOOK_TITLE);
        cells[2] = first_author;
        cells[3] = "";
        cells[4] = additional_authors;
        cells[5] = isbn10;
        cells[6] = isbn13;
        cells[7] = rating;
        cells[8] = "";
        cells[9] = "";
        cells[10] = book_get(book, BOOK_FORMAT);
        cells[11] = "";
        cells[12] = "";
        cells[13] = "";
        cells[14] = date_read;
        cells[15] = date_added;
        cells[16] = book_get(book, BOOK_TAGS);
        cells[17] = "";
        cells[18] = shelf;
        cells[19] = book_get(book, BOOK_REVIEW);
        cells[20] = "";
        cells[21] = "";
        cells[22] = read_count;
        cells[23] = owned_copy(book) ? "1" : "0";
        if (csv_table_append(table, cells, 24) != 0) {
            free(first_author);
            free(additional_authors);
            free(isbn);
            goto memory_error;
        }
        free(first_author);
        free(additional_authors);
        free(isbn);
    }
    return 0;

memory_error:
    set_error(error, error_size, "Out of memory while creating the StoryGraph import CSV");
    return -1;
}

int storygraph_export_backup(const Library *library, CsvTable *table, char *error, size_t error_size)
{
    const char *headers[BOOK_FIELD_COUNT];
    size_t row_index;
    int field;
    for (field = 0; field < BOOK_FIELD_COUNT; ++field) {
        headers[field] = book_field_header((BookField)field);
    }
    if (csv_table_append(table, headers, BOOK_FIELD_COUNT) != 0) {
        goto memory_error;
    }
    for (row_index = 0; row_index < library->count; ++row_index) {
        const char *cells[BOOK_FIELD_COUNT];
        for (field = 0; field < BOOK_FIELD_COUNT; ++field) {
            cells[field] = book_get(&library->books[row_index], (BookField)field);
        }
        if (csv_table_append(table, cells, BOOK_FIELD_COUNT) != 0) {
            goto memory_error;
        }
    }
    return 0;

memory_error:
    set_error(error, error_size, "Out of memory while creating the local backup CSV");
    return -1;
}

int storygraph_load_backup(Library *library, const CsvTable *table, char *error, size_t error_size)
{
    int columns[BOOK_FIELD_COUNT];
    int field;
    size_t row_index;
    if (table->count == 0 || csv_find_header(table, "Title") < 0 || csv_find_header(table, "Local Progress") < 0) {
        set_error(error, error_size, "This is not a pocketbook-storygraph backup CSV");
        return -1;
    }
    for (field = 0; field < BOOK_FIELD_COUNT; ++field) {
        columns[field] = csv_find_header(table, book_field_header((BookField)field));
    }
    for (row_index = 1; row_index < table->count; ++row_index) {
        Book book;
        book_init(&book);
        for (field = 0; field < BOOK_FIELD_COUNT; ++field) {
            if (columns[field] >= 0 && book_set(&book, (BookField)field, csv_cell(table, row_index, (size_t)columns[field])) != 0) {
                book_free(&book);
                set_error(error, error_size, "Out of memory while loading row %lu", (unsigned long)(row_index + 1));
                return -1;
            }
        }
        if (is_blank(book_get(&book, BOOK_TITLE))) {
            book_free(&book);
            continue;
        }
        if (set_defaults(&book) != 0 || library_add(library, &book) != 0) {
            book_free(&book);
            set_error(error, error_size, "Out of memory while loading row %lu", (unsigned long)(row_index + 1));
            return -1;
        }
        book_free(&book);
    }
    return 0;
}
