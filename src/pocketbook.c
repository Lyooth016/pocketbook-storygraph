#define _POSIX_C_SOURCE 200809L
#include "pocketbook.h"

#include <sqlite3.h>

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char pocketbook_query[] =
    "SELECT b.id, b.title, b.author, b.series, b.ts_added, b.isbn,"
    " s.cpage, s.npage, s.opentime, s.position_ts, s.completed, s.completed_ts,"
    " s.bookid IS NOT NULL,"
    " (SELECT f.id FROM files f WHERE f.book_id = b.id ORDER BY f.storageid, f.id LIMIT 1),"
    " (SELECT f.fast_hash FROM files f WHERE f.book_id = b.id ORDER BY f.storageid, f.id LIMIT 1),"
    " (SELECT f.ext FROM files f WHERE f.book_id = b.id ORDER BY f.storageid, f.id LIMIT 1),"
    " (SELECT CASE WHEN fo.name IS NULL OR fo.name = '' THEN f.filename"
    " ELSE fo.name || '/' || f.filename END FROM files f"
    " LEFT JOIN folders fo ON fo.id = f.folder_id"
    " WHERE f.book_id = b.id ORDER BY f.storageid, f.id LIMIT 1)"
    " FROM books_impl b"
    " LEFT JOIN books_settings s ON s.bookid = b.id"
    " AND s.profileid = (SELECT MIN(id) FROM profiles)"
    " WHERE b.hidden = 0"
    " AND EXISTS (SELECT 1 FROM files f WHERE f.book_id = b.id)"
    " ORDER BY b.id";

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

static char *duplicate_column(sqlite3_stmt *statement, int column)
{
    const unsigned char *text = sqlite3_column_text(statement, column);
    int length = sqlite3_column_bytes(statement, column);
    char *copy;
    size_t start = 0;
    size_t end;
    if (text == NULL || length <= 0) {
        return duplicate_string("");
    }
    copy = malloc((size_t)length + 1);
    if (copy == NULL) {
        return NULL;
    }
    memcpy(copy, text, (size_t)length);
    copy[length] = '\0';
    end = (size_t)length;
    while (start < end && isspace((unsigned char)copy[start])) {
        ++start;
    }
    while (end > start && isspace((unsigned char)copy[end - 1])) {
        --end;
    }
    if (start > 0) {
        memmove(copy, copy + start, end - start);
    }
    copy[end - start] = '\0';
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

static int parse_integer(const char *text, long long *value)
{
    char *end;
    long long parsed;
    while (isspace((unsigned char)*text)) {
        ++text;
    }
    if (*text == '\0') {
        return 0;
    }
    errno = 0;
    parsed = strtoll(text, &end, 10);
    while (isspace((unsigned char)*end)) {
        ++end;
    }
    if (end == text || *end != '\0' || errno == ERANGE) {
        return 0;
    }
    *value = parsed;
    return 1;
}

static int field_integer_equal(const Book *book, BookField field, long long value)
{
    long long existing;
    return parse_integer(book_get(book, field), &existing) && existing == value;
}

static void free_book_fields(PocketBookBook *book)
{
    free(book->title);
    free(book->authors);
    free(book->series);
    free(book->isbn);
    free(book->format);
    free(book->path);
    free(book->fast_hash);
    memset(book, 0, sizeof(*book));
}

void pocketbook_library_init(PocketBookLibrary *library)
{
    library->books = NULL;
    library->count = 0;
    library->capacity = 0;
}

void pocketbook_library_free(PocketBookLibrary *library)
{
    size_t index;
    for (index = 0; index < library->count; ++index) {
        free_book_fields(&library->books[index]);
    }
    free(library->books);
    pocketbook_library_init(library);
}

static int pocketbook_library_append(PocketBookLibrary *library, sqlite3_stmt *statement)
{
    PocketBookBook book;
    long long open_time = sqlite3_column_int64(statement, 8);
    long long position_ts = sqlite3_column_int64(statement, 9);
    int completed = sqlite3_column_int(statement, 10) != 0;
    int has_row = sqlite3_column_int(statement, 12) != 0;
    memset(&book, 0, sizeof(book));
    book.id = sqlite3_column_int64(statement, 0);
    book.date_added = sqlite3_column_int64(statement, 4);
    book.current_page = sqlite3_column_int64(statement, 6);
    book.page_count = sqlite3_column_int64(statement, 7);
    book.open_time = open_time;
    book.position_ts = position_ts;
    book.completed_ts = sqlite3_column_int64(statement, 11);
    book.completed = completed;
    book.has_settings = has_row && (open_time > 0 || position_ts > 0 || completed ||
                                    sqlite3_column_type(statement, 6) != SQLITE_NULL ||
                                    sqlite3_column_type(statement, 7) != SQLITE_NULL);
    book.file_id = sqlite3_column_int64(statement, 13);
    book.title = duplicate_column(statement, 1);
    book.authors = duplicate_column(statement, 2);
    book.series = duplicate_column(statement, 3);
    book.isbn = duplicate_column(statement, 5);
    book.fast_hash = duplicate_column(statement, 14);
    book.format = duplicate_column(statement, 15);
    book.path = duplicate_column(statement, 16);
    if (book.title == NULL || book.authors == NULL || book.series == NULL ||
        book.isbn == NULL || book.fast_hash == NULL || book.format == NULL || book.path == NULL) {
        free_book_fields(&book);
        return -1;
    }
    if (library->count == library->capacity) {
        size_t capacity = library->capacity == 0 ? 32 : library->capacity * 2;
        PocketBookBook *books = realloc(library->books, capacity * sizeof(*books));
        if (books == NULL) {
            free_book_fields(&book);
            return -1;
        }
        library->books = books;
        library->capacity = capacity;
    }
    library->books[library->count++] = book;
    return 0;
}

int pocketbook_library_load(const char *path, PocketBookLibrary *library, char *error, size_t error_size)
{
    sqlite3 *database = NULL;
    sqlite3_stmt *statement = NULL;
    int status;
    int result = -1;
    pocketbook_library_init(library);
    status = sqlite3_open_v2(path, &database, SQLITE_OPEN_READONLY, NULL);
    if (status != SQLITE_OK) {
        set_error(error, error_size, "Cannot open the PocketBook library read-only: %s",
                  database == NULL ? "SQLite error" : sqlite3_errmsg(database));
        if (database != NULL) {
            sqlite3_close(database);
        }
        return -1;
    }
    sqlite3_busy_timeout(database, 2000);
    if (sqlite3_exec(database, "BEGIN", NULL, NULL, NULL) != SQLITE_OK) {
        set_error(error, error_size, "Cannot start the PocketBook library read: %s", sqlite3_errmsg(database));
        goto cleanup;
    }
    status = sqlite3_prepare_v2(database, pocketbook_query, -1, &statement, NULL);
    if (status != SQLITE_OK) {
        set_error(error, error_size, "This PocketBook firmware library format is not supported: %s",
                  sqlite3_errmsg(database));
        goto cleanup;
    }
    while ((status = sqlite3_step(statement)) == SQLITE_ROW) {
        if (pocketbook_library_append(library, statement) != 0) {
            set_error(error, error_size, "Out of memory while reading the PocketBook library");
            goto cleanup;
        }
    }
    if (status != SQLITE_DONE) {
        set_error(error, error_size, "Cannot read the PocketBook library: %s", sqlite3_errmsg(database));
        goto cleanup;
    }
    if (sqlite3_exec(database, "COMMIT", NULL, NULL, NULL) != SQLITE_OK) {
        set_error(error, error_size, "Cannot finish the PocketBook library read: %s", sqlite3_errmsg(database));
        goto cleanup;
    }
    result = 0;

cleanup:
    if (result != 0) {
        sqlite3_exec(database, "ROLLBACK", NULL, NULL, NULL);
        pocketbook_library_free(library);
    }
    sqlite3_finalize(statement);
    sqlite3_close(database);
    return result;
}

int pocketbook_book_progress(const PocketBookBook *book)
{
    long long page;
    long long pages;
    long long progress;
    if (!book->has_settings) {
        return -1;
    }
    if (book->completed) {
        return 100;
    }
    page = book->current_page;
    pages = book->page_count;
    if (page < 0 || pages <= 0) {
        return -1;
    }
    if (page >= pages) {
        return 99;
    }
    progress = (page * 100 + pages / 2) / pages;
    if (progress < 0) {
        return 0;
    }
    if (progress > 99) {
        return 99;
    }
    return (int)progress;
}

void pocketbook_sync_plan_init(PocketBookSyncPlan *plan)
{
    memset(plan, 0, sizeof(*plan));
}

void pocketbook_sync_plan_free(PocketBookSyncPlan *plan)
{
    free(plan->local_to_pb);
    free(plan->added);
    free(plan->updated);
    free(plan->missing);
    pocketbook_sync_plan_init(plan);
}

static size_t find_pocketbook_id(const PocketBookLibrary *pocketbook, long long id)
{
    size_t low = 0;
    size_t high = pocketbook->count;
    while (low < high) {
        size_t middle = low + (high - low) / 2;
        long long candidate = pocketbook->books[middle].id;
        if (candidate < id) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    if (low < pocketbook->count && pocketbook->books[low].id == id) {
        return low;
    }
    return POCKETBOOK_NO_MATCH;
}

static int pocketbook_linked(const Book *book)
{
    return book_get(book, BOOK_PB_BOOK_ID)[0] != '\0' ||
           book_get(book, BOOK_PB_FILE_ID)[0] != '\0' ||
           book_get(book, BOOK_PB_PATH)[0] != '\0' ||
           book_get(book, BOOK_PB_FAST_HASH)[0] != '\0';
}

static int file_identity_matches(const PocketBookBook *pb, const Book *local)
{
    if (pb->file_id > 0 && field_integer_equal(local, BOOK_PB_FILE_ID, pb->file_id)) {
        return 1;
    }
    if (pb->fast_hash[0] != '\0' && text_equal(pb->fast_hash, book_get(local, BOOK_PB_FAST_HASH))) {
        return 1;
    }
    if (pb->path[0] != '\0' && text_equal(pb->path, book_get(local, BOOK_PB_PATH))) {
        return 1;
    }
    return 0;
}

static int metadata_matches(const PocketBookBook *pb, const Book *local)
{
    const char *local_isbn = book_get(local, BOOK_ISBN_UID);
    if (pb->isbn[0] != '\0' && local_isbn[0] != '\0') {
        return text_equal(pb->isbn, local_isbn);
    }
    if (pb->title[0] == '\0' || book_get(local, BOOK_TITLE)[0] == '\0') {
        return 0;
    }
    return text_equal(pb->title, book_get(local, BOOK_TITLE)) &&
           text_equal(pb->authors, book_get(local, BOOK_AUTHORS));
}

static size_t find_unique_file_match(const Library *local, const PocketBookBook *pb,
                                     const size_t *local_to_pb)
{
    size_t index;
    size_t match = POCKETBOOK_NO_MATCH;
    for (index = 0; index < local->count; ++index) {
        if (local_to_pb[index] == POCKETBOOK_NO_MATCH &&
            file_identity_matches(pb, &local->books[index])) {
            if (match != POCKETBOOK_NO_MATCH) {
                return POCKETBOOK_NO_MATCH;
            }
            match = index;
        }
    }
    return match;
}

static size_t find_unique_metadata_match(const Library *local, const PocketBookBook *pb,
                                         const size_t *local_to_pb)
{
    size_t index;
    size_t match = POCKETBOOK_NO_MATCH;
    for (index = 0; index < local->count; ++index) {
        if (local_to_pb[index] != POCKETBOOK_NO_MATCH || pocketbook_linked(&local->books[index])) {
            continue;
        }
        if (metadata_matches(pb, &local->books[index])) {
            if (match != POCKETBOOK_NO_MATCH) {
                return POCKETBOOK_NO_MATCH;
            }
            match = index;
        }
    }
    return match;
}

static int string_field_differs(const Book *local, BookField field, const char *value)
{
    return !text_equal(book_get(local, field), value);
}

static int pocketbook_update_needed(const Book *local, const PocketBookBook *pb)
{
    int progress = pocketbook_book_progress(pb);
    const char *shelf = book_status_shelf(local);
    if (!field_integer_equal(local, BOOK_PB_BOOK_ID, pb->id) ||
        !field_integer_equal(local, BOOK_PB_FILE_ID, pb->file_id) ||
        string_field_differs(local, BOOK_PB_PATH, pb->path) ||
        string_field_differs(local, BOOK_PB_FAST_HASH, pb->fast_hash)) {
        return 1;
    }
    if (pb->title[0] != '\0' && string_field_differs(local, BOOK_TITLE, pb->title)) {
        return 1;
    }
    if (pb->authors[0] != '\0' && string_field_differs(local, BOOK_AUTHORS, pb->authors)) {
        return 1;
    }
    if (pb->isbn[0] != '\0' && string_field_differs(local, BOOK_ISBN_UID, pb->isbn)) {
        return 1;
    }
    if (pb->format[0] != '\0' && string_field_differs(local, BOOK_FORMAT, pb->format[0] == '.' ? pb->format + 1 : pb->format)) {
        return 1;
    }
    if (pb->has_settings) {
        char completed[2];
        completed[0] = pb->completed ? '1' : '0';
        completed[1] = '\0';
        if (!field_integer_equal(local, BOOK_PB_POSITION_TS, pb->position_ts) ||
            string_field_differs(local, BOOK_PB_COMPLETED, completed)) {
            return 1;
        }
        if (progress >= 0 && progress != book_progress(local)) {
            return 1;
        }
        if (pb->completed && !text_equal(shelf, "read")) {
            return 1;
        }
        if (!pb->completed && text_equal(shelf, "read")) {
            return 1;
        }
        if (!pb->completed && progress > 0 && text_equal(shelf, "to-read")) {
            return 1;
        }
    } else if (book_get(local, BOOK_PB_POSITION_TS)[0] != '\0' ||
               book_get(local, BOOK_PB_COMPLETED)[0] != '\0') {
        return 1;
    }
    return 0;
}

int pocketbook_sync_plan_build(const Library *local, const PocketBookLibrary *pocketbook,
                               PocketBookSyncPlan *plan, char *error, size_t error_size)
{
    unsigned char *pb_matched = NULL;
    size_t index;
    pocketbook_sync_plan_init(plan);
    plan->local_count = local->count;
    plan->pb_count = pocketbook->count;
    if (local->count > 0) {
        plan->local_to_pb = malloc(local->count * sizeof(*plan->local_to_pb));
        plan->updated = malloc(local->count * sizeof(*plan->updated));
        plan->missing = malloc(local->count * sizeof(*plan->missing));
    }
    if (pocketbook->count > 0) {
        plan->added = malloc(pocketbook->count * sizeof(*plan->added));
        pb_matched = calloc(pocketbook->count, sizeof(*pb_matched));
    }
    if ((local->count > 0 && (plan->local_to_pb == NULL || plan->updated == NULL || plan->missing == NULL)) ||
        (pocketbook->count > 0 && (plan->added == NULL || pb_matched == NULL))) {
        set_error(error, error_size, "Out of memory while planning PocketBook sync");
        free(pb_matched);
        pocketbook_sync_plan_free(plan);
        return -1;
    }
    for (index = 0; index < local->count; ++index) {
        long long id;
        size_t pb_index;
        plan->local_to_pb[index] = POCKETBOOK_NO_MATCH;
        if (!parse_integer(book_get(&local->books[index], BOOK_PB_BOOK_ID), &id) || id <= 0) {
            continue;
        }
        pb_index = find_pocketbook_id(pocketbook, id);
        if (pb_index != POCKETBOOK_NO_MATCH && !pb_matched[pb_index]) {
            plan->local_to_pb[index] = pb_index;
            pb_matched[pb_index] = 1;
        }
    }
    for (index = 0; index < pocketbook->count; ++index) {
        size_t local_index;
        if (pb_matched[index]) {
            continue;
        }
        local_index = find_unique_file_match(local, &pocketbook->books[index], plan->local_to_pb);
        if (local_index != POCKETBOOK_NO_MATCH) {
            plan->local_to_pb[local_index] = index;
            pb_matched[index] = 1;
        }
    }
    for (index = 0; index < pocketbook->count; ++index) {
        size_t local_index;
        if (pb_matched[index]) {
            continue;
        }
        local_index = find_unique_metadata_match(local, &pocketbook->books[index], plan->local_to_pb);
        if (local_index != POCKETBOOK_NO_MATCH) {
            plan->local_to_pb[local_index] = index;
            pb_matched[index] = 1;
        }
    }
    for (index = 0; index < pocketbook->count; ++index) {
        if (!pb_matched[index]) {
            plan->added[plan->added_count++] = index;
        }
    }
    for (index = 0; index < local->count; ++index) {
        size_t pb_index = plan->local_to_pb[index];
        if (pb_index != POCKETBOOK_NO_MATCH) {
            if (pocketbook_update_needed(&local->books[index], &pocketbook->books[pb_index])) {
                plan->updated[plan->updated_count++] = index;
            }
        } else if (pocketbook_linked(&local->books[index])) {
            plan->missing[plan->missing_count++] = index;
        }
    }
    free(pb_matched);
    return 0;
}

static int timestamp_date(long long timestamp, char output[11])
{
    time_t value;
    struct tm local;
    if (timestamp <= 0) {
        return 0;
    }
    value = (time_t)timestamp;
    if ((long long)value != timestamp || localtime_r(&value, &local) == NULL ||
        strftime(output, 11, "%Y/%m/%d", &local) == 0) {
        return 0;
    }
    return 1;
}

static int set_integer_field(Book *book, BookField field, long long value, int blank_zero)
{
    char text[32];
    if (blank_zero && value == 0) {
        return book_set(book, field, "");
    }
    snprintf(text, sizeof(text), "%lld", value);
    return book_set(book, field, text);
}

static int update_identity(Book *book, const PocketBookBook *pb)
{
    const char *completed = pb->has_settings ? (pb->completed ? "1" : "0") : "";
    if (set_integer_field(book, BOOK_PB_BOOK_ID, pb->id, 1) != 0 ||
        set_integer_field(book, BOOK_PB_FILE_ID, pb->file_id, 1) != 0 ||
        book_set(book, BOOK_PB_PATH, pb->path) != 0 ||
        book_set(book, BOOK_PB_FAST_HASH, pb->fast_hash) != 0 ||
        (pb->has_settings && set_integer_field(book, BOOK_PB_POSITION_TS, pb->position_ts, 0) != 0) ||
        (!pb->has_settings && book_set(book, BOOK_PB_POSITION_TS, "") != 0) ||
        book_set(book, BOOK_PB_COMPLETED, completed) != 0) {
        return -1;
    }
    return 0;
}

static int update_from_pocketbook(Book *book, const PocketBookBook *pb)
{
    int progress = pocketbook_book_progress(pb);
    const char *format = pb->format[0] == '.' ? pb->format + 1 : pb->format;
    if (update_identity(book, pb) != 0) {
        return -1;
    }
    if ((pb->title[0] != '\0' && book_set(book, BOOK_TITLE, pb->title) != 0) ||
        (pb->authors[0] != '\0' && book_set(book, BOOK_AUTHORS, pb->authors) != 0) ||
        (pb->isbn[0] != '\0' && book_set(book, BOOK_ISBN_UID, pb->isbn) != 0) ||
        (format[0] != '\0' && book_set(book, BOOK_FORMAT, format) != 0)) {
        return -1;
    }
    if (pb->has_settings) {
        long long read_timestamp = pb->position_ts > 0 ? pb->position_ts : pb->open_time;
        char date[11];
        if (progress >= 0 && set_integer_field(book, BOOK_LOCAL_PROGRESS, progress, 0) != 0) {
            return -1;
        }
        if (pb->completed) {
            if (book_set(book, BOOK_READ_STATUS, "read") != 0) {
                return -1;
            }
            if ((is_blank(book_get(book, BOOK_READ_COUNT)) ||
                 text_equal(book_get(book, BOOK_READ_COUNT), "0")) &&
                book_set(book, BOOK_READ_COUNT, "1") != 0) {
                return -1;
            }
            if (pb->completed_ts > 0) {
                read_timestamp = pb->completed_ts;
            }
        } else {
            const char *shelf = book_status_shelf(book);
            if (text_equal(shelf, "read") || (progress > 0 && text_equal(shelf, "to-read"))) {
                if (book_set(book, BOOK_READ_STATUS, "currently-reading") != 0) {
                    return -1;
                }
            }
        }
        if (read_timestamp > 0 && timestamp_date(read_timestamp, date) &&
            book_set(book, BOOK_LAST_DATE_READ, date) != 0) {
            return -1;
        }
    }
    return book_set(book, BOOK_LOCAL_MODIFIED, "1");
}

static int create_from_pocketbook(Book *book, const PocketBookBook *pb)
{
    char date[11];
    const char *title = pb->title[0] != '\0' ? pb->title : pb->path;
    book_init(book);
    if (!timestamp_date(pb->date_added, date)) {
        book_current_date(date);
    }
    if (book_set(book, BOOK_TITLE, title) != 0 ||
        book_set(book, BOOK_AUTHORS, pb->authors) != 0 ||
        book_set(book, BOOK_READ_STATUS, "to-read") != 0 ||
        book_set(book, BOOK_DATE_ADDED, date) != 0 ||
        book_set(book, BOOK_STAR_RATING, "0") != 0 ||
        book_set(book, BOOK_READ_COUNT, "0") != 0 ||
        book_set(book, BOOK_LOCAL_PROGRESS, "0") != 0 ||
        update_from_pocketbook(book, pb) != 0) {
        book_free(book);
        return -1;
    }
    return 0;
}

static void remove_local_book(Library *local, size_t index)
{
    book_free(&local->books[index]);
    if (index + 1 < local->count) {
        memmove(&local->books[index], &local->books[index + 1],
                (local->count - index - 1) * sizeof(*local->books));
    }
    --local->count;
}

int pocketbook_sync_apply(Library *local, const PocketBookLibrary *pocketbook,
                          const PocketBookSyncPlan *plan, const unsigned char *delete_missing,
                          char *error, size_t error_size)
{
    size_t index;
    if (local->count != plan->local_count || pocketbook->count != plan->pb_count) {
        set_error(error, error_size, "The library changed after the sync preview. Run Sync again.");
        return -1;
    }
    for (index = 0; index < plan->added_count; ++index) {
        size_t pb_index = plan->added[index];
        Book book;
        if (pb_index >= pocketbook->count) {
            set_error(error, error_size, "The PocketBook sync preview is invalid. Run Sync again.");
            return -1;
        }
        if (create_from_pocketbook(&book, &pocketbook->books[pb_index]) != 0 ||
            library_add(local, &book) != 0) {
            book_free(&book);
            set_error(error, error_size, "Out of memory while adding PocketBook books");
            return -1;
        }
        book_free(&book);
    }
    for (index = 0; index < plan->updated_count; ++index) {
        size_t local_index = plan->updated[index];
        size_t pb_index;
        if (local_index >= plan->local_count) {
            set_error(error, error_size, "The PocketBook sync preview is invalid. Run Sync again.");
            return -1;
        }
        pb_index = plan->local_to_pb[local_index];
        if (pb_index >= pocketbook->count ||
            update_from_pocketbook(&local->books[local_index], &pocketbook->books[pb_index]) != 0) {
            set_error(error, error_size, "Out of memory while updating PocketBook books");
            return -1;
        }
    }
    for (index = plan->missing_count; index > 0; --index) {
        size_t missing_index = index - 1;
        size_t local_index = plan->missing[missing_index];
        if (local_index >= plan->local_count) {
            set_error(error, error_size, "The PocketBook sync preview is invalid. Run Sync again.");
            return -1;
        }
        if (delete_missing != NULL && delete_missing[missing_index]) {
            remove_local_book(local, local_index);
        }
    }
    return 0;
}
