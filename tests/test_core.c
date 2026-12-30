#include "csv.h"
#include "model.h"
#include "storage.h"
#include "storygraph.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "Check failed at %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        return 1; \
    } \
} while (0)

static const char *cell(const CsvTable *table, size_t row, const char *header)
{
    int column = csv_find_header(table, header);
    return column < 0 ? NULL : csv_cell(table, row, (size_t)column);
}

static const char goodreads_header[] =
    "Book Id,Title,Author,Author l-f,Additional Authors,ISBN,ISBN13,My Rating,Average Rating,Publisher,Binding,Number of Pages,Year Published,Original Publication Year,Date Read,Date Added,Bookshelves,Bookshelves with positions,Exclusive Shelf,My Review,Spoiler,Private Notes,Read Count,Owned Copies\r\n";

static int check_crlf_file(const char *path)
{
    FILE *file = fopen(path, "rb");
    unsigned char data[8192];
    size_t length;
    size_t index;
    int quoted = 0;
    CHECK(file != NULL);
    length = fread(data, 1, sizeof(data), file);
    CHECK(!ferror(file));
    CHECK(length < sizeof(data));
    CHECK(fclose(file) == 0);
    CHECK(length >= sizeof(goodreads_header) - 1);
    CHECK(memcmp(data, goodreads_header, sizeof(goodreads_header) - 1) == 0);
    for (index = 0; index < length; ++index) {
        if (data[index] == '"') {
            if (quoted && index + 1 < length && data[index + 1] == '"') {
                ++index;
                continue;
            }
            quoted = !quoted;
        } else if (!quoted && data[index] == '\r') {
            CHECK(index + 1 < length && data[index + 1] == '\n');
        } else if (!quoted && data[index] == '\n') {
            CHECK(index > 0 && data[index - 1] == '\r');
        }
    }
    CHECK(!quoted);
    CHECK(length >= 2 && data[length - 2] == '\r' && data[length - 1] == '\n');
    return 0;
}

static Book *find_title(Library *library, const char *title)
{
    size_t index;
    for (index = 0; index < library->count; ++index) {
        if (strcmp(book_get(&library->books[index], BOOK_TITLE), title) == 0) {
            return &library->books[index];
        }
    }
    return NULL;
}

static int test_csv_parser(void)
{
    const char input[] = "\xef\xbb\xbfTitle,Authors,Review\r\n\"A, B\",\"Jane \"\"J\"\" Doe\",\"line one\nline two\"\r\n";
    CsvTable table;
    char error[128];
    csv_table_init(&table);
    CHECK(csv_parse(input, sizeof(input) - 1, &table, error, sizeof(error)) == 0);
    CHECK(table.count == 2);
    CHECK(strcmp(csv_cell(&table, 0, 0), "Title") == 0);
    CHECK(strcmp(csv_cell(&table, 1, 0), "A, B") == 0);
    CHECK(strcmp(csv_cell(&table, 1, 1), "Jane \"J\" Doe") == 0);
    CHECK(strcmp(csv_cell(&table, 1, 2), "line one\nline two") == 0);
    csv_table_free(&table);
    return 0;
}

static int test_import_export_and_storage(const char *fixture, const char *storage_path)
{
    Library library;
    Library loaded;
    CsvTable input;
    CsvTable output;
    StorygraphImportResult result;
    Book *book;
    char error[256];
    char import_path[1024];
    int written;
    size_t index;

    library_init(&library);
    csv_table_init(&input);
    csv_table_init(&output);
    CHECK(csv_parse_file(fixture, &input, error, sizeof(error)) == 0);
    CHECK(storygraph_import(&library, &input, &result, error, sizeof(error)) == 0);
    CHECK(result.added == 3);
    CHECK(result.updated == 0);
    CHECK(result.skipped == 1);
    CHECK(library.count == 3);

    book = find_title(&library, "A & B");
    CHECK(book != NULL);
    CHECK(strcmp(book_get(book, BOOK_AUTHORS), "Jane Doe, John Smith") == 0);
    CHECK(strcmp(book_status_shelf(book), "currently-reading") == 0);
    CHECK(book_set_progress(book, 42) == 0);
    CHECK(book_cycle_rating(book) == 0);
    CHECK(book_set(book, BOOK_REVIEW, "Local first line\n\nLocal third line") == 0);
    CHECK(book_progress(book) == 42);
    CHECK(book_rating(book) == 1);

    CHECK(storygraph_import(&library, &input, &result, error, sizeof(error)) == 0);
    CHECK(result.added == 0);
    CHECK(result.updated == 3);
    CHECK(result.skipped == 1);
    book = find_title(&library, "A & B");
    CHECK(book != NULL);
    CHECK(book_progress(book) == 42);
    CHECK(book_rating(book) == 1);
    CHECK(strcmp(book_status_shelf(book), "currently-reading") == 0);
    CHECK(strcmp(book_get(book, BOOK_REVIEW), "Local first line\n\nLocal third line") == 0);

    book = find_title(&library, "Unfinished Example");
    CHECK(book != NULL);
    CHECK(book_set(book, BOOK_AUTHORS, "") == 0);
    CHECK(storygraph_export_import(&library, &output, error, sizeof(error)) == 0);
    CHECK(output.count == 4);
    CHECK(output.rows[0].count == 24);
    for (index = 1; index < output.count; ++index) {
        CHECK(output.rows[index].count == 24);
    }
    CHECK(strcmp(cell(&output, 0, "Title"), "Title") == 0);
    CHECK(strcmp(cell(&output, 0, "Exclusive Shelf"), "Exclusive Shelf") == 0);
    CHECK(strcmp(cell(&output, 0, "Read Count"), "Read Count") == 0);
    CHECK(strcmp(cell(&output, 1, "ISBN13"), "9780441478125") == 0);
    CHECK(strcmp(cell(&output, 1, "My Rating"), "4.25") == 0);
    CHECK(strcmp(cell(&output, 1, "Bookshelves"), "science-fiction,classics") == 0);
    CHECK(strcmp(cell(&output, 1, "Exclusive Shelf"), "read") == 0);
    CHECK(strcmp(cell(&output, 1, "Owned Copies"), "1") == 0);
    CHECK(strcmp(cell(&output, 1, "Date Read"), "2024/01/20") == 0);
    CHECK(strcmp(cell(&output, 2, "Date Read"), "") == 0);
    CHECK(strcmp(cell(&output, 2, "Author"), "Jane Doe") == 0);
    CHECK(strcmp(cell(&output, 2, "Additional Authors"), "John Smith") == 0);
    CHECK(strcmp(cell(&output, 2, "ISBN"), "0306406152") == 0);
    CHECK(strcmp(cell(&output, 2, "My Rating"), "1") == 0);
    CHECK(strcmp(cell(&output, 2, "My Review"), "Local first line\n\nLocal third line") == 0);
    CHECK(strcmp(cell(&output, 3, "ISBN"), "") == 0);
    CHECK(strcmp(cell(&output, 3, "ISBN13"), "") == 0);
    CHECK(strcmp(cell(&output, 3, "Exclusive Shelf"), "did-not-finish") == 0);
    CHECK(strcmp(cell(&output, 1, "Book Id"), "") == 0);
    CHECK(strcmp(cell(&output, 1, "Author l-f"), "") == 0);
    CHECK(strcmp(cell(&output, 3, "Author"), "Unknown") == 0);
    written = snprintf(import_path, sizeof(import_path), "%s.import", storage_path);
    CHECK(written > 0 && (size_t)written < sizeof(import_path));
    CHECK(csv_write_file_crlf(import_path, &output, error, sizeof(error)) == 0);
    CHECK(check_crlf_file(import_path) == 0);
    remove(import_path);
    csv_table_free(&output);
    csv_table_init(&output);

    CHECK(storygraph_export_backup(&library, &output, error, sizeof(error)) == 0);
    library_init(&loaded);
    CHECK(storygraph_load_backup(&loaded, &output, error, sizeof(error)) == 0);
    CHECK(loaded.count == library.count);
    book = find_title(&loaded, "A & B");
    CHECK(book != NULL);
    CHECK(book_progress(book) == 42);
    CHECK(strcmp(book_get(book, BOOK_REVIEW), "Local first line\n\nLocal third line") == 0);
    library_free(&loaded);
    csv_table_free(&output);
    csv_table_init(&output);

    CHECK(storage_save(storage_path, &library, error, sizeof(error)) == 0);
    library_init(&loaded);
    CHECK(storage_load(storage_path, &loaded, error, sizeof(error)) == 0);
    CHECK(loaded.count == 3);
    book = find_title(&loaded, "A & B");
    CHECK(book != NULL);
    CHECK(book_progress(book) == 42);
    CHECK(book_set_progress(book, 43) == 0);
    library_free(&loaded);
    CHECK(storage_save(storage_path, &library, error, sizeof(error)) == 0);

    for (index = 0; index < library.count; ++index) {
        CHECK(book_get(&library.books[index], BOOK_TITLE)[0] != '\0');
    }
    remove(storage_path);
    library_free(&loaded);
    library_free(&library);
    csv_table_free(&input);
    csv_table_free(&output);
    return 0;
}

static int test_rejects_non_storygraph(void)
{
    const char input[] = "Title,Author,Exclusive Shelf\n\"Example\",\"Jane Doe\",\"read\"\n";
    CsvTable table;
    Library library;
    StorygraphImportResult result;
    char error[128];
    csv_table_init(&table);
    library_init(&library);
    CHECK(csv_parse(input, sizeof(input) - 1, &table, error, sizeof(error)) == 0);
    CHECK(storygraph_import(&library, &table, &result, error, sizeof(error)) == -1);
    CHECK(strstr(error, "Authors") != NULL);
    CHECK(library.count == 0);
    library_free(&library);
    csv_table_free(&table);
    return 0;
}

static int test_status_and_rating(void)
{
    Book book;
    book_init(&book);
    CHECK(book_set(&book, BOOK_TITLE, "Example") == 0);
    CHECK(book_set(&book, BOOK_READ_STATUS, "to-read") == 0);
    CHECK(book_cycle_status(&book) == 0);
    CHECK(strcmp(book_status_shelf(&book), "currently-reading") == 0);
    CHECK(book_cycle_status(&book) == 0);
    CHECK(strcmp(book_status_shelf(&book), "read") == 0);
    CHECK(book_progress(&book) == 100);
    CHECK(book_set_progress(&book, 80) == 0);
    CHECK(strcmp(book_status_shelf(&book), "currently-reading") == 0);
    CHECK(book_cycle_status(&book) == 0);
    CHECK(strcmp(book_status_shelf(&book), "read") == 0);
    CHECK(book_cycle_status(&book) == 0);
    CHECK(strcmp(book_status_shelf(&book), "did-not-finish") == 0);
    CHECK(book_cycle_status(&book) == 0);
    CHECK(strcmp(book_status_shelf(&book), "to-read") == 0);
    CHECK(book_progress(&book) == 0);
    CHECK(book_set(&book, BOOK_STAR_RATING, "0") == 0);
    CHECK(book_adjust_rating(&book, -1) == 0);
    CHECK(strcmp(book_get(&book, BOOK_STAR_RATING), "0") == 0);
    CHECK(book_adjust_rating(&book, 1) == 0);
    CHECK(strcmp(book_get(&book, BOOK_STAR_RATING), "0.25") == 0);
    CHECK(book_adjust_rating(&book, 1) == 0);
    CHECK(strcmp(book_get(&book, BOOK_STAR_RATING), "0.5") == 0);
    CHECK(book_adjust_rating(&book, 2) == 0);
    CHECK(strcmp(book_get(&book, BOOK_STAR_RATING), "1") == 0);
    CHECK(book_set(&book, BOOK_STAR_RATING, "4.75") == 0);
    CHECK(book_adjust_rating(&book, 1) == 0);
    CHECK(strcmp(book_get(&book, BOOK_STAR_RATING), "5") == 0);
    CHECK(book_adjust_rating(&book, 1) == 0);
    CHECK(strcmp(book_get(&book, BOOK_STAR_RATING), "5") == 0);
    CHECK(book_adjust_rating(&book, -1) == 0);
    CHECK(strcmp(book_get(&book, BOOK_STAR_RATING), "4.75") == 0);
    CHECK(book_set(&book, BOOK_STAR_RATING, "0.25") == 0);
    CHECK(book_adjust_rating(&book, -1) == 0);
    CHECK(strcmp(book_get(&book, BOOK_STAR_RATING), "0") == 0);
    CHECK(book_set_rating_quarters(&book, 17) == 0);
    CHECK(strcmp(book_get(&book, BOOK_STAR_RATING), "4.25") == 0);
    CHECK(book_set_rating_quarters(&book, 21) == 0);
    CHECK(strcmp(book_get(&book, BOOK_STAR_RATING), "5") == 0);
    CHECK(book_set_rating_quarters(&book, -1) == 0);
    CHECK(strcmp(book_get(&book, BOOK_STAR_RATING), "0") == 0);
    CHECK(book_is_modified(&book));
    book_free(&book);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "Usage: test_core FIXTURE STORAGE_PATH\n");
        return 2;
    }
    if (test_csv_parser() != 0 ||
        test_import_export_and_storage(argv[1], argv[2]) != 0 ||
        test_rejects_non_storygraph() != 0 ||
        test_status_and_rating() != 0) {
        return 1;
    }
    puts("All core tests passed");
    return 0;
}
