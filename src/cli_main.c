#include "csv.h"
#include "model.h"
#include "storage.h"
#include "storygraph.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(FILE *stream)
{
    fprintf(stream,
            "Usage:\n"
            "  pocketbook-storygraph-cli list LIBRARY\n"
            "  pocketbook-storygraph-cli import LIBRARY STORYGRAPH_CSV\n"
            "  pocketbook-storygraph-cli export LIBRARY GOODREADS_CSV BACKUP_CSV\n"
            "  pocketbook-storygraph-cli add LIBRARY TITLE AUTHORS [ISBN]\n"
            "  pocketbook-storygraph-cli progress LIBRARY TITLE_OR_ISBN PERCENT\n"
            "  pocketbook-storygraph-cli status LIBRARY TITLE_OR_ISBN\n"
            "  pocketbook-storygraph-cli rate LIBRARY TITLE_OR_ISBN\n");
}

static int find_book(const Library *library, const char *query, size_t *index)
{
    size_t candidate;
    for (candidate = 0; candidate < library->count; ++candidate) {
        const Book *book = &library->books[candidate];
        if (strcmp(book_get(book, BOOK_TITLE), query) == 0 || strcmp(book_get(book, BOOK_ISBN_UID), query) == 0) {
            *index = candidate;
            return 1;
        }
    }
    return 0;
}

static int load(const char *path, Library *library)
{
    char error[256];
    library_init(library);
    if (storage_load(path, library, error, sizeof(error)) != 0) {
        fprintf(stderr, "%s\n", error);
        library_free(library);
        return -1;
    }
    return 0;
}

static int save(const char *path, const Library *library)
{
    char error[256];
    if (storage_save(path, library, error, sizeof(error)) != 0) {
        fprintf(stderr, "%s\n", error);
        return -1;
    }
    return 0;
}

static int command_list(const char *path)
{
    Library library;
    size_t index;
    if (load(path, &library) != 0) {
        return 1;
    }
    for (index = 0; index < library.count; ++index) {
        const Book *book = &library.books[index];
        printf("%lu\t%s\t%d%%\t%s\t%s\n",
               (unsigned long)(index + 1),
               book_status_shelf(book),
               book_progress(book),
               book_get(book, BOOK_TITLE),
               book_get(book, BOOK_AUTHORS));
    }
    library_free(&library);
    return 0;
}

static int command_import(const char *path, const char *csv_path)
{
    Library library;
    CsvTable table;
    StorygraphImportResult result;
    char error[256];
    int status = 1;
    if (load(path, &library) != 0) {
        return 1;
    }
    csv_table_init(&table);
    if (csv_parse_file(csv_path, &table, error, sizeof(error)) != 0) {
        fprintf(stderr, "%s\n", error);
        goto cleanup;
    }
    if (storygraph_import(&library, &table, &result, error, sizeof(error)) != 0) {
        fprintf(stderr, "%s\n", error);
        goto cleanup;
    }
    if (save(path, &library) != 0) {
        goto cleanup;
    }
    printf("Imported %lu added, %lu updated, %lu skipped\n",
           (unsigned long)result.added,
           (unsigned long)result.updated,
           (unsigned long)result.skipped);
    status = 0;

cleanup:
    csv_table_free(&table);
    library_free(&library);
    return status;
}

static int command_export(const char *path, const char *import_path, const char *backup_path)
{
    Library library;
    CsvTable table;
    char error[256];
    int status = 1;
    if (load(path, &library) != 0) {
        return 1;
    }
    csv_table_init(&table);
    if (storygraph_export_import(&library, &table, error, sizeof(error)) != 0 ||
        csv_write_file_crlf(import_path, &table, error, sizeof(error)) != 0) {
        fprintf(stderr, "%s\n", error);
        goto cleanup;
    }
    csv_table_free(&table);
    csv_table_init(&table);
    if (storygraph_export_backup(&library, &table, error, sizeof(error)) != 0 ||
        csv_write_file(backup_path, &table, error, sizeof(error)) != 0) {
        fprintf(stderr, "%s\n", error);
        goto cleanup;
    }
    printf("Wrote %s and %s\n", import_path, backup_path);
    status = 0;

cleanup:
    csv_table_free(&table);
    library_free(&library);
    return status;
}

static int command_add(const char *path, const char *title, const char *authors, const char *isbn)
{
    Library library;
    Book book;
    char date[11];
    size_t existing;
    int status = 1;
    if (load(path, &library) != 0) {
        return 1;
    }
    book_init(&book);
    book_current_date(date);
    if (book_set(&book, BOOK_TITLE, title) != 0 ||
        book_set(&book, BOOK_AUTHORS, authors) != 0 ||
        book_set(&book, BOOK_ISBN_UID, isbn) != 0 ||
        book_set(&book, BOOK_READ_STATUS, "to-read") != 0 ||
        book_set(&book, BOOK_DATE_ADDED, date) != 0 ||
        book_set(&book, BOOK_STAR_RATING, "0") != 0 ||
        book_set(&book, BOOK_READ_COUNT, "0") != 0 ||
        book_set(&book, BOOK_LOCAL_PROGRESS, "0") != 0 ||
        book_set(&book, BOOK_LOCAL_MODIFIED, "1") != 0) {
        fprintf(stderr, "Out of memory while adding the book\n");
        goto cleanup;
    }
    if (library_find(&library, &book, &existing)) {
        fprintf(stderr, "That book is already in the library\n");
        goto cleanup;
    }
    if (library_add(&library, &book) != 0) {
        fprintf(stderr, "Out of memory while adding the book\n");
        goto cleanup;
    }
    if (save(path, &library) != 0) {
        goto cleanup;
    }
    status = 0;

cleanup:
    book_free(&book);
    library_free(&library);
    return status;
}

static int command_update(const char *path, const char *query, const char *value, int operation)
{
    Library library;
    size_t index;
    int status = 1;
    if (load(path, &library) != 0) {
        return 1;
    }
    if (!find_book(&library, query, &index)) {
        fprintf(stderr, "Book not found: %s\n", query);
        goto cleanup;
    }
    if (operation == 0) {
        char *end;
        long progress = strtol(value, &end, 10);
        if (end == value || *end != '\0' || progress < 0 || progress > 100) {
            fprintf(stderr, "Progress must be an integer from 0 to 100\n");
            goto cleanup;
        }
        if (book_set_progress(&library.books[index], (int)progress) != 0) {
            fprintf(stderr, "Out of memory while updating progress\n");
            goto cleanup;
        }
    } else if (operation == 1) {
        if (book_cycle_status(&library.books[index]) != 0) {
            fprintf(stderr, "Out of memory while updating status\n");
            goto cleanup;
        }
    } else if (book_cycle_rating(&library.books[index]) != 0) {
        fprintf(stderr, "Out of memory while updating rating\n");
        goto cleanup;
    }
    if (save(path, &library) != 0) {
        goto cleanup;
    }
    status = 0;

cleanup:
    library_free(&library);
    return status;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        usage(stderr);
        return 2;
    }
    if (strcmp(argv[1], "list") == 0 && argc == 3) {
        return command_list(argv[2]);
    }
    if (strcmp(argv[1], "import") == 0 && argc == 4) {
        return command_import(argv[2], argv[3]);
    }
    if (strcmp(argv[1], "export") == 0 && argc == 5) {
        return command_export(argv[2], argv[3], argv[4]);
    }
    if (strcmp(argv[1], "add") == 0 && (argc == 5 || argc == 6)) {
        return command_add(argv[2], argv[3], argv[4], argc == 6 ? argv[5] : "");
    }
    if (strcmp(argv[1], "progress") == 0 && argc == 5) {
        return command_update(argv[2], argv[3], argv[4], 0);
    }
    if (strcmp(argv[1], "status") == 0 && argc == 4) {
        return command_update(argv[2], argv[3], NULL, 1);
    }
    if (strcmp(argv[1], "rate") == 0 && argc == 4) {
        return command_update(argv[2], argv[3], NULL, 2);
    }
    usage(stderr);
    return 2;
}
