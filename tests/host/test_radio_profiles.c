// SPDX-License-Identifier: GPL-3.0-or-later
// Storage tests for radio_profiles.c with temporary test file paths.
#include "radio_profiles.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define make_dir(p) _mkdir(p)
#define remove_dir(p) _rmdir(p)
#else
#include <sys/stat.h>
#include <unistd.h>
#define make_dir(p) mkdir(p, 0700)
#define remove_dir(p) rmdir(p)
#endif

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static const char *GOOD =
    "profile testid\n"
    "name = Test Radio\n"
    "proto = kenwood\n"
    "caps = ssb, power\n"
    "max_w = 50\n"
    "band = 14-14.35\n";
static const char *GOOD2 =
    "profile testid\n"
    "name = New Radio\n"
    "proto = yaesu\n"
    "band = 28-29.7\n";
static const char *BAD =
    "profile badid\n"
    "name = Bad\n"
    "proto = nope\n"
    "band = 15-14\n";

static int read_text(const char *path, char *out, int cap)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return -1;
    size_t n = fread(out, 1, (size_t)cap - 1, f);
    bool err = ferror(f) != 0;
    fclose(f);
    if (err)
        return -1;
    out[n] = 0;
    return (int)n;
}

static void write_text(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    CHECK(f != NULL);
    if (f) {
        fputs(text, f);
        fclose(f);
    }
}

static bool exists(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f)
        fclose(f);
    return f != NULL;
}

static void clean_all(void)
{
    remove(RP_FILE_PATH);
    remove(RP_TMP_PATH);
    remove(RP_BAK_PATH);
}

static void make_bad_dir(const char *path)
{
    remove(path);
    CHECK(make_dir(path) == 0);
    char child[160];
    snprintf(child, sizeof(child), "%s/child", path);
    write_text(child, "x");
}

static void clean_bad_dir(const char *path)
{
    char child[160];
    snprintf(child, sizeof(child), "%s/child", path);
    remove(child);
    remove_dir(path);
}

static void test_save_load_clear(void)
{
    clean_all();
    radio_profiles_init();
    rp_override_status_t st;
    radio_profiles_status(&st);
    CHECK(st.state == RP_OVERRIDE_NOT_READY && st.count == 0);

    rp_error_t errors[4];
    int count = -1;
    char err[64] = "";
    CHECK(!radio_profiles_save_file(GOOD, (int)strlen(GOOD), errors, 4, &count, err, sizeof(err)));
    CHECK(count == 0 && strstr(err, "storage is not ready") != NULL);
    CHECK(!radio_profiles_clear_file(err, sizeof(err)) && strstr(err, "storage is not ready") != NULL);
    CHECK(radio_profiles_find_id("testid") == NULL);

    radio_profiles_storage_ready();
    radio_profiles_status(&st);
    CHECK(st.state == RP_OVERRIDE_NONE && st.count == 0 && st.nerrors == 0);

    CHECK(radio_profiles_save_file(GOOD, (int)strlen(GOOD), errors, 4, &count, err, sizeof(err)));
    CHECK(count == 1 && err[0] == 0);
    radio_profiles_status(&st);
    CHECK(st.state == RP_OVERRIDE_ACTIVE && st.count == 1 && st.nerrors == 0);
    rp_profile_copy_t cp;
    CHECK(radio_profiles_copy_id("testid", &cp));
    CHECK(strcmp(cp.p.label, "Test Radio") == 0 && cp.p.max_w == 50 && cp.p.nbands == 1);
    CHECK(cp.p.bands[0].low_hz == 14000000u && cp.p.bands[0].high_hz == 14350000u);
    char text[RP_FILE_MAX + 1];
    CHECK(radio_profiles_text(text, sizeof(text)) == (int)strlen(GOOD) && strcmp(text, GOOD) == 0);
    CHECK(read_text(RP_FILE_PATH, text, sizeof(text)) == (int)strlen(GOOD) && strcmp(text, GOOD) == 0);
    CHECK(!exists(RP_TMP_PATH) && !exists(RP_BAK_PATH));

    // a bad save leaves the active set and file unchanged
    CHECK(!radio_profiles_save_file(BAD, (int)strlen(BAD), errors, 4, &count, err, sizeof(err)));
    CHECK(count > 0 && errors[0].line > 0);
    radio_profiles_status(&st);
    CHECK(st.state == RP_OVERRIDE_ACTIVE && st.count == 1);
    CHECK(radio_profiles_find_id("testid") != NULL && radio_profiles_find_id("badid") == NULL);
    CHECK(read_text(RP_FILE_PATH, text, sizeof(text)) == (int)strlen(GOOD) && strcmp(text, GOOD) == 0);
    CHECK(!exists(RP_TMP_PATH) && !exists(RP_BAK_PATH));

    // reboot loads the saved file
    radio_profiles_init();
    radio_profiles_storage_ready();
    radio_profiles_status(&st);
    CHECK(st.state == RP_OVERRIDE_ACTIVE && st.count == 1);
    CHECK(radio_profiles_copy_id("testid", &cp) && strcmp(cp.p.label, "Test Radio") == 0);

    // a bad file on disk keeps built-ins active and keeps raw text for editing
    write_text(RP_FILE_PATH, BAD);
    radio_profiles_init();
    radio_profiles_storage_ready();
    radio_profiles_status(&st);
    CHECK(st.state == RP_OVERRIDE_ERROR && st.nerrors > 0 && st.count == 0);
    CHECK(!radio_profiles_copy_id("testid", &cp));
    CHECK(radio_profiles_copy_id("g90", &cp) && cp.p.builtin);
    CHECK(radio_profiles_text(text, sizeof(text)) == (int)strlen(BAD) && strcmp(text, BAD) == 0);

    CHECK(radio_profiles_clear_file(err, sizeof(err)));
    radio_profiles_status(&st);
    CHECK(st.state == RP_OVERRIDE_NONE && st.nerrors == 0);
    CHECK(!exists(RP_FILE_PATH));

    // oversized file is rejected at boot
    FILE *f = fopen(RP_FILE_PATH, "wb");
    CHECK(f != NULL);
    if (f) {
        for (int i = 0; i < 5000; i++)
            fputc('#', f);
        fclose(f);
    }
    radio_profiles_init();
    radio_profiles_storage_ready();
    radio_profiles_status(&st);
    CHECK(st.state == RP_OVERRIDE_ERROR && st.nerrors == 1 && st.errors[0].line == 0);
    CHECK(radio_profiles_copy_id("g90", &cp) && cp.p.builtin);
    CHECK(radio_profiles_text(text, sizeof(text)) == 0);
    CHECK(radio_profiles_clear_file(err, sizeof(err)));
}

static void test_save_failure(void)
{
    clean_all();
    radio_profiles_init();
    radio_profiles_storage_ready();
    rp_error_t errors[4] = { 0 };
    int count = -1;
    char err[64] = "";
    CHECK(radio_profiles_save_file(GOOD, (int)strlen(GOOD), errors, 4, &count, err, sizeof(err)));
    rp_override_status_t st;
    rp_profile_copy_t cp;

    // temp write failure keeps the old file and active profile
    make_bad_dir(RP_TMP_PATH);
    CHECK(!radio_profiles_save_file(GOOD2, (int)strlen(GOOD2), errors, 4, &count, err, sizeof(err)));
    CHECK(count == 0 && err[0] != 0);
    clean_bad_dir(RP_TMP_PATH);
    radio_profiles_status(&st);
    CHECK(st.state == RP_OVERRIDE_ACTIVE && st.count == 1);
    CHECK(radio_profiles_copy_id("testid", &cp) && strcmp(cp.p.label, "Test Radio") == 0);
    char text[RP_FILE_MAX + 1];
    CHECK(read_text(RP_FILE_PATH, text, sizeof(text)) == (int)strlen(GOOD) && strcmp(text, GOOD) == 0);
    CHECK(!exists(RP_TMP_PATH));

    // install failure (backup path blocked) keeps the old file and active profile
    make_bad_dir(RP_BAK_PATH);
    CHECK(!radio_profiles_save_file(GOOD2, (int)strlen(GOOD2), errors, 4, &count, err, sizeof(err)));
    CHECK(count == 0 && err[0] != 0);
    clean_bad_dir(RP_BAK_PATH);
    radio_profiles_status(&st);
    CHECK(st.state == RP_OVERRIDE_ACTIVE && st.count == 1);
    CHECK(radio_profiles_copy_id("testid", &cp) && strcmp(cp.p.label, "Test Radio") == 0);
    CHECK(read_text(RP_FILE_PATH, text, sizeof(text)) == (int)strlen(GOOD) && strcmp(text, GOOD) == 0);
    CHECK(radio_profiles_text(text, sizeof(text)) == (int)strlen(GOOD) && strcmp(text, GOOD) == 0);
    CHECK(!exists(RP_TMP_PATH));

    // a save after the failure works and replaces the file
    CHECK(radio_profiles_save_file(GOOD2, (int)strlen(GOOD2), errors, 4, &count, err, sizeof(err)));
    CHECK(count == 1);
    CHECK(read_text(RP_FILE_PATH, text, sizeof(text)) == (int)strlen(GOOD2) && strcmp(text, GOOD2) == 0);
    CHECK(radio_profiles_copy_id("testid", &cp) && strcmp(cp.p.label, "New Radio") == 0);
}

static void test_backup_recovery(void)
{
    clean_all();
    // simulate a crash between old -> .bak and temp -> old
    write_text(RP_BAK_PATH, GOOD);
    write_text(RP_TMP_PATH, "profile partial\n");
    radio_profiles_init();
    radio_profiles_storage_ready();
    rp_override_status_t st;
    radio_profiles_status(&st);
    CHECK(st.state == RP_OVERRIDE_ACTIVE && st.count == 1);
    rp_profile_copy_t cp;
    CHECK(radio_profiles_copy_id("testid", &cp) && strcmp(cp.p.label, "Test Radio") == 0);
    CHECK(!exists(RP_BAK_PATH) && !exists(RP_TMP_PATH));
    CHECK(exists(RP_FILE_PATH));

    // stale backup with a good main file is removed and ignored
    write_text(RP_BAK_PATH, GOOD2);
    radio_profiles_init();
    radio_profiles_storage_ready();
    CHECK(radio_profiles_copy_id("testid", &cp) && strcmp(cp.p.label, "Test Radio") == 0);
    CHECK(!exists(RP_BAK_PATH));
}

static void test_factory_reset(void)
{
    clean_all();
    radio_profiles_init();
    radio_profiles_storage_ready();
    rp_error_t errors[4] = { 0 };
    int count = -1;
    char err[64] = "";
    CHECK(radio_profiles_save_file(GOOD, (int)strlen(GOOD), errors, 4, &count, err, sizeof(err)));
    CHECK(radio_profiles_factory_reset());
    rp_override_status_t st;
    radio_profiles_status(&st);
    CHECK(st.state == RP_OVERRIDE_NONE && st.count == 0 && st.nerrors == 0);
    CHECK(!exists(RP_FILE_PATH) && !exists(RP_TMP_PATH) && !exists(RP_BAK_PATH));
    rp_profile_copy_t cp;
    CHECK(!radio_profiles_copy_id("testid", &cp));
    CHECK(radio_profiles_copy_id("g90", &cp) && cp.p.builtin);

    // a file that cannot be deleted reports an error instead of "none"
    clean_all();
    radio_profiles_init();
    radio_profiles_storage_ready();
    make_bad_dir(RP_FILE_PATH);
    CHECK(!radio_profiles_factory_reset());
    radio_profiles_status(&st);
    CHECK(st.state == RP_OVERRIDE_ERROR && st.nerrors > 0);
    clean_bad_dir(RP_FILE_PATH);
}

int main(void)
{
    test_save_load_clear();
    test_save_failure();
    test_backup_recovery();
    test_factory_reset();
    clean_all();
    printf(fails ? "%d FAILED\n" : "radio profile storage tests passed\n", fails);
    return fails ? 1 : 0;
}
