#include "csv.h"
#include "model.h"
#include "pocketbook.h"
#include "storygraph.h"

#include <sqlite3.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "Check failed at %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        return 1; \
    } \
} while (0)

static const char fixture_sql[] =
    "PRAGMA journal_mode=WAL;"
    "PRAGMA wal_autocheckpoint=0;"
    "CREATE TABLE profiles(id INTEGER PRIMARY KEY, name TEXT);"
    "CREATE TABLE books_impl(id INTEGER PRIMARY KEY, title TEXT, author TEXT, series TEXT,"
    " ts_added INTEGER, isbn TEXT, hidden INTEGER NOT NULL DEFAULT 0);"
    "CREATE TABLE books_settings(bookid INTEGER, profileid INTEGER, position TEXT,"
    " position_ts INTEGER, cpage INTEGER, npage INTEGER, opentime INTEGER,"
    " completed INTEGER, completed_ts INTEGER, PRIMARY KEY(bookid, profileid));"
    "CREATE TABLE folders(id INTEGER PRIMARY KEY, storageid INTEGER, name TEXT);"
    "CREATE TABLE files(id INTEGER PRIMARY KEY, storageid INTEGER, folder_id INTEGER,"
    " book_id INTEGER, filename TEXT, fast_hash TEXT, ext TEXT);"
    "INSERT INTO profiles VALUES(1, 'default');"
    "INSERT INTO folders VALUES(1, 1, '/mnt/ext1/books');"
    "INSERT INTO books_impl VALUES"
    "(1, 'Alpha', 'Author A', '', 1704067200, '9780306406157', 0),"
    "(2, 'Beta', 'Author B', '', 1704153600, '', 0),"
    "(3, 'Hidden', 'Author H', '', 1704153600, '', 1),"
    "(4, 'Finished', 'Author F', '', 1704153600, '', 0),"
    "(5, 'No Pages', 'Author E', '', 1704153600, '', 0),"
    "(6, 'Ambiguous', 'Same Author', '', 1704153600, '', 0),"
    "(7, 'Almost', 'Author L', '', 1704153600, '', 0);"
    "INSERT INTO files VALUES"
    "(101, 1, 1, 1, 'alpha.epub', 'HASH-A', 'epub'),"
    "(102, 1, 1, 2, 'beta.pdf', 'HASH-B', 'pdf'),"
    "(103, 1, 1, 3, 'hidden.epub', 'HASH-H', 'epub'),"
    "(104, 1, 1, 4, 'finished.epub', 'HASH-F', 'epub'),"
    "(105, 1, 1, 5, 'nopages.epub', 'HASH-N', 'epub'),"
    "(106, 1, 1, 6, 'ambiguous.epub', 'HASH-D', 'epub'),"
    "(107, 1, 1, 7, 'almost.epub', 'HASH-L', 'epub');"
    "INSERT INTO books_settings VALUES"
    "(1, 1, 'pbr:/webkit?##epubcfi(test)', 1704200000, 45, 100, 1704190000, 0, 0),"
    "(4, 1, 'pbr:/webkit?##epubcfi(done)', 1704300000, 10, 10, 1704290000, 1, 1704300000),"
    "(5, 1, NULL, NULL, NULL, NULL, 0, 0, 0),"
    "(6, 1, NULL, 1704400000, 10, 100, 1704390000, 0, 0),"
    "(7, 1, NULL, 1704500000, 100, 100, 1704490000, 0, 0);";

static long long scalar_integer(sqlite3 *database, const char *query)
{
    sqlite3_stmt *statement = NULL;
    long long value = -1;
    if (sqlite3_prepare_v2(database, query, -1, &statement, NULL) != SQLITE_OK) {
        return -1;
    }
    if (sqlite3_step(statement) == SQLITE_ROW) {
        value = sqlite3_column_int64(statement, 0);
    }
    sqlite3_finalize(statement);
    return value;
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

static Book *find_pocketbook_link(Library *library, const char *id)
{
    size_t index;
    for (index = 0; index < library->count; ++index) {
        if (strcmp(book_get(&library->books[index], BOOK_PB_BOOK_ID), id) == 0) {
            return &library->books[index];
        }
    }
    return NULL;
}

static PocketBookBook *find_pocketbook_book(PocketBookLibrary *library, long long id)
{
    size_t index;
    for (index = 0; index < library->count; ++index) {
        if (library->books[index].id == id) {
            return &library->books[index];
        }
    }
    return NULL;
}

static int add_local(Library *library, const char *title, const char *authors,
                     const char *status, int progress)
{
    Book book;
    char value[4];
    int result;
    book_init(&book);
    snprintf(value, sizeof(value), "%d", progress);
    result = book_set(&book, BOOK_TITLE, title);
    if (result == 0) result = book_set(&book, BOOK_AUTHORS, authors);
    if (result == 0) result = book_set(&book, BOOK_READ_STATUS, status);
    if (result == 0) result = book_set(&book, BOOK_DATE_ADDED, "2024/01/01");
    if (result == 0) result = book_set(&book, BOOK_STAR_RATING, "0");
    if (result == 0) result = book_set(&book, BOOK_READ_COUNT, "0");
    if (result == 0) result = book_set(&book, BOOK_LOCAL_PROGRESS, value);
    if (result == 0) result = book_set(&book, BOOK_LOCAL_MODIFIED, "0");
    if (result == 0) result = library_add(library, &book);
    book_free(&book);
    return result;
}

static int test_sync(const char *path)
{
    sqlite3 *database = NULL;
    PocketBookLibrary pocketbook;
    PocketBookSyncPlan plan;
    PocketBookSyncPlan second_plan;
    Library local;
    Library applied;
    Library deleted;
    Library restored;
    CsvTable table;
    StorygraphImportResult import_result;
    unsigned char *delete_missing = NULL;
    char error[256];
    char *sqlite_error = NULL;
    char wal_path[1024];
    long long data_version;
    size_t alpha_index;
    size_t removed_index;
    size_t duplicate_a_index;
    size_t duplicate_b_index;
    size_t no_pages_index;
    Book *book;
    int result = 1;

    pocketbook_library_init(&pocketbook);
    pocketbook_sync_plan_init(&plan);
    pocketbook_sync_plan_init(&second_plan);
    library_init(&local);
    library_init(&applied);
    library_init(&deleted);
    library_init(&restored);
    csv_table_init(&table);
    snprintf(wal_path, sizeof(wal_path), "%s-wal", path);
    remove(path);
    remove(wal_path);
    snprintf(wal_path, sizeof(wal_path), "%s-shm", path);
    remove(wal_path);
    CHECK(sqlite3_open(path, &database) == SQLITE_OK);
    CHECK(sqlite3_exec(database, fixture_sql, NULL, NULL, &sqlite_error) == SQLITE_OK);
    sqlite3_free(sqlite_error);
    snprintf(wal_path, sizeof(wal_path), "%s-wal", path);
    CHECK(access(wal_path, F_OK) == 0);
    data_version = scalar_integer(database, "PRAGMA data_version");
    CHECK(data_version >= 0);

    CHECK(pocketbook_library_load(path, &pocketbook, error, sizeof(error)) == 0);
    CHECK(pocketbook.count == 6);
    CHECK(find_pocketbook_book(&pocketbook, 3) == NULL);
    book = NULL;
    CHECK(find_pocketbook_book(&pocketbook, 1) != NULL);
    CHECK(pocketbook_book_progress(find_pocketbook_book(&pocketbook, 1)) == 45);
    CHECK(pocketbook_book_progress(find_pocketbook_book(&pocketbook, 4)) == 100);
    CHECK(pocketbook_book_progress(find_pocketbook_book(&pocketbook, 5)) == -1);
    CHECK(pocketbook_book_progress(find_pocketbook_book(&pocketbook, 7)) == 99);
    CHECK(strcmp(find_pocketbook_book(&pocketbook, 1)->path, "/mnt/ext1/books/alpha.epub") == 0);

    library_init(&local);
    CHECK(add_local(&local, "Alpha", "Author A", "currently-reading", 40) == 0);
    alpha_index = local.count - 1;
    book = &local.books[alpha_index];
    CHECK(book_set(book, BOOK_ISBN_UID, "9780306406157") == 0);
    CHECK(book_set(book, BOOK_STAR_RATING, "4") == 0);
    CHECK(book_set(book, BOOK_PB_BOOK_ID, "1") == 0);
    CHECK(book_set(book, BOOK_PB_FILE_ID, "101") == 0);
    CHECK(book_set(book, BOOK_PB_PATH, "/mnt/ext1/books/alpha.epub") == 0);
    CHECK(book_set(book, BOOK_PB_FAST_HASH, "HASH-A") == 0);
    CHECK(book_set(book, BOOK_PB_POSITION_TS, "1704100000") == 0);
    CHECK(book_set(book, BOOK_PB_COMPLETED, "0") == 0);
    CHECK(add_local(&local, "Removed", "Nobody", "currently-reading", 33) == 0);
    removed_index = local.count - 1;
    book = &local.books[removed_index];
    CHECK(book_set(book, BOOK_PB_BOOK_ID, "99") == 0);
    CHECK(book_set(book, BOOK_PB_FILE_ID, "999") == 0);
    CHECK(book_set(book, BOOK_PB_PATH, "/gone.epub") == 0);
    CHECK(book_set(book, BOOK_PB_FAST_HASH, "GONE") == 0);
    CHECK(add_local(&local, "Manual", "Local Author", "to-read", 0) == 0);
    CHECK(add_local(&local, "Ambiguous", "Same Author", "currently-reading", 11) == 0);
    duplicate_a_index = local.count - 1;
    CHECK(add_local(&local, "Ambiguous", "Same Author", "currently-reading", 22) == 0);
    duplicate_b_index = local.count - 1;
    CHECK(add_local(&local, "No Pages", "Author E", "currently-reading", 27) == 0);
    no_pages_index = local.count - 1;

    CHECK(pocketbook_sync_plan_build(&local, &pocketbook, &plan, error, sizeof(error)) == 0);
    CHECK(plan.added_count == 4);
    CHECK(plan.updated_count == 2);
    CHECK(plan.missing_count == 1);
    CHECK(plan.missing[0] == removed_index);
    CHECK(plan.local_to_pb[alpha_index] != POCKETBOOK_NO_MATCH);
    CHECK(plan.local_to_pb[no_pages_index] != POCKETBOOK_NO_MATCH);
    CHECK(plan.local_to_pb[duplicate_a_index] == POCKETBOOK_NO_MATCH);
    CHECK(plan.local_to_pb[duplicate_b_index] == POCKETBOOK_NO_MATCH);
    delete_missing = calloc(plan.missing_count, sizeof(*delete_missing));
    CHECK(delete_missing != NULL);
    CHECK(delete_missing[0] == 0);

    CHECK(library_clone(&applied, &local) == 0);
    CHECK(pocketbook_sync_apply(&applied, &pocketbook, &plan, delete_missing, error, sizeof(error)) == 0);
    CHECK(applied.count == 10);
    CHECK(local.count == 6);
    CHECK(book_progress(&local.books[alpha_index]) == 40);
    CHECK(find_title(&applied, "Removed") != NULL);
    CHECK(find_title(&applied, "Manual") != NULL);
    book = find_title(&applied, "Alpha");
    CHECK(book != NULL);
    CHECK(book_progress(book) == 45);
    CHECK(book_rating(book) == 4);
    CHECK(strcmp(book_status_shelf(book), "currently-reading") == 0);
    CHECK(strcmp(book_get(book, BOOK_PB_POSITION_TS), "1704200000") == 0);
    CHECK(strcmp(book_get(book, BOOK_FORMAT), "epub") == 0);
    CHECK(book_is_modified(book));
    book = find_title(&applied, "Beta");
    CHECK(book != NULL);
    CHECK(book_progress(book) == 0);
    CHECK(strcmp(book_status_shelf(book), "to-read") == 0);
    book = find_title(&applied, "Finished");
    CHECK(book != NULL);
    CHECK(book_progress(book) == 100);
    CHECK(strcmp(book_status_shelf(book), "read") == 0);
    CHECK(strcmp(book_get(book, BOOK_READ_COUNT), "1") == 0);
    book = &applied.books[no_pages_index];
    CHECK(book_progress(book) == 27);
    CHECK(strcmp(book_get(book, BOOK_PB_BOOK_ID), "5") == 0);
    CHECK(book_progress(&applied.books[duplicate_a_index]) == 11);
    CHECK(book_progress(&applied.books[duplicate_b_index]) == 22);
    book = find_pocketbook_link(&applied, "6");
    CHECK(book != NULL);
    CHECK(book_progress(book) == 10);
    book = find_pocketbook_link(&applied, "7");
    CHECK(book != NULL);
    CHECK(book_progress(book) == 99);
    CHECK(strcmp(book_status_shelf(book), "currently-reading") == 0);

    CHECK(pocketbook_sync_plan_build(&applied, &pocketbook, &second_plan, error, sizeof(error)) == 0);
    CHECK(second_plan.added_count == 0);
    CHECK(second_plan.updated_count == 0);
    CHECK(second_plan.missing_count == 1);
    delete_missing[0] = 1;
    CHECK(library_clone(&deleted, &applied) == 0);
    CHECK(pocketbook_sync_apply(&deleted, &pocketbook, &second_plan, delete_missing, error, sizeof(error)) == 0);
    CHECK(deleted.count == 9);
    CHECK(find_title(&deleted, "Removed") == NULL);
    CHECK(find_title(&deleted, "Manual") != NULL);
    CHECK(find_title(&deleted, "Alpha") != NULL);
    pocketbook_sync_plan_free(&second_plan);
    CHECK(pocketbook_sync_plan_build(&deleted, &pocketbook, &second_plan, error, sizeof(error)) == 0);
    CHECK(second_plan.added_count == 0);
    CHECK(second_plan.updated_count == 0);
    CHECK(second_plan.missing_count == 0);

    csv_table_init(&table);
    CHECK(storygraph_export_backup(&applied, &table, error, sizeof(error)) == 0);
    CHECK(storygraph_load_backup(&restored, &table, error, sizeof(error)) == 0);
    CHECK(restored.count == applied.count);
    book = find_title(&restored, "Alpha");
    CHECK(book != NULL);
    CHECK(book_progress(book) == 45);
    CHECK(strcmp(book_get(book, BOOK_PB_BOOK_ID), "1") == 0);
    CHECK(strcmp(book_get(book, BOOK_PB_FAST_HASH), "HASH-A") == 0);
    library_free(&restored);
    library_init(&restored);
    csv_table_free(&table);
    csv_table_init(&table);

    CHECK(csv_parse("Title,Authors,Read Status,Star Rating\nAlpha,Author A,read,5\n",
                    sizeof("Title,Authors,Read Status,Star Rating\nAlpha,Author A,read,5\n") - 1,
                    &table, error, sizeof(error)) == 0);
    CHECK(storygraph_import(&restored, &table, &import_result, error, sizeof(error)) == 0);
    CHECK(import_result.added == 1);
    csv_table_free(&table);
    csv_table_init(&table);
    CHECK(csv_parse("Title,Authors,Read Status,Star Rating\nAlpha,Author A,read,5\n",
                    sizeof("Title,Authors,Read Status,Star Rating\nAlpha,Author A,read,5\n") - 1,
                    &table, error, sizeof(error)) == 0);
    library_free(&restored);
    library_init(&restored);
    CHECK(library_clone(&restored, &applied) == 0);
    CHECK(storygraph_import(&restored, &table, &import_result, error, sizeof(error)) == 0);
    CHECK(import_result.added == 0);
    CHECK(import_result.updated == 1);
    book = find_title(&restored, "Alpha");
    CHECK(book != NULL);
    CHECK(strcmp(book_get(book, BOOK_PB_BOOK_ID), "1") == 0);
    CHECK(strcmp(book_get(book, BOOK_PB_FAST_HASH), "HASH-A") == 0);
    CHECK(book_progress(book) == 45);
    CHECK(book_rating(book) == 4);

    CHECK(scalar_integer(database, "PRAGMA data_version") == data_version);
    CHECK(scalar_integer(database, "SELECT cpage FROM books_settings WHERE bookid=1") == 45);
    CHECK(scalar_integer(database, "SELECT COUNT(*) FROM books_impl") == 7);
    CHECK(scalar_integer(database, "SELECT COUNT(*) FROM files") == 7);
    result = 0;

    free(delete_missing);
    csv_table_free(&table);
    library_free(&restored);
    library_free(&deleted);
    library_free(&applied);
    library_free(&local);
    pocketbook_sync_plan_free(&second_plan);
    pocketbook_sync_plan_free(&plan);
    pocketbook_library_free(&pocketbook);
    sqlite3_close(database);
    remove(path);
    snprintf(wal_path, sizeof(wal_path), "%s-wal", path);
    remove(wal_path);
    snprintf(wal_path, sizeof(wal_path), "%s-shm", path);
    remove(wal_path);
    return result;
}

static int test_stale_identity(void)
{
    Library local;
    PocketBookLibrary pocketbook;
    PocketBookBook pocketbook_book;
    PocketBookSyncPlan plan;
    char error[128];
    library_init(&local);
    pocketbook_library_init(&pocketbook);
    pocketbook_sync_plan_init(&plan);
    memset(&pocketbook_book, 0, sizeof(pocketbook_book));
    pocketbook_book.id = 2;
    pocketbook_book.file_id = 102;
    pocketbook_book.title = (char *)"Beta";
    pocketbook_book.authors = (char *)"Author B";
    pocketbook_book.series = (char *)"";
    pocketbook_book.isbn = (char *)"";
    pocketbook_book.format = (char *)"epub";
    pocketbook_book.path = (char *)"/mnt/ext1/books/beta.epub";
    pocketbook_book.fast_hash = (char *)"NEW-HASH";
    pocketbook.books = &pocketbook_book;
    pocketbook.count = 1;
    pocketbook.capacity = 1;
    CHECK(add_local(&local, "Beta", "Author B", "currently-reading", 20) == 0);
    CHECK(book_set(&local.books[0], BOOK_PB_FILE_ID, "999") == 0);
    CHECK(book_set(&local.books[0], BOOK_PB_PATH, "/old/beta.epub") == 0);
    CHECK(book_set(&local.books[0], BOOK_PB_FAST_HASH, "OLD-HASH") == 0);
    CHECK(pocketbook_sync_plan_build(&local, &pocketbook, &plan, error, sizeof(error)) == 0);
    CHECK(plan.added_count == 1);
    CHECK(plan.updated_count == 0);
    CHECK(plan.missing_count == 1);
    CHECK(plan.local_to_pb[0] == POCKETBOOK_NO_MATCH);
    pocketbook_sync_plan_free(&plan);
    library_free(&local);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Usage: test_pocketbook FIXTURE_DB\n");
        return 2;
    }
    if (test_sync(argv[1]) != 0 || test_stale_identity() != 0) {
        return 1;
    }
    puts("All PocketBook sync tests passed");
    return 0;
}
