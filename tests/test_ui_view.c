#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/ui_view.h"

static fs_ui_view base(fs_lang lang)
{
    fs_ui_view v;
    memset(&v, 0, sizeof(v));
    v.lang = lang;
    v.version = "0.2.0";
    v.battery_percent = 80;
    v.wifi_bars = 2;
    v.comps[0] = (fs_uv_comp){.enabled = true, .title = "Luma3DS", .folder_files = -1};
    v.comps[1] = (fs_uv_comp){.enabled = true, .title = "GodMode9", .folder_files = -1};
    v.rate_remaining = -1;
    v.minutes_since_check = -1;
    v.can_check = true;
    v.progress_permille = -1;
    return v;
}

static fs_ui_model build(const fs_ui_view *v)
{
    fs_ui_model m;
    memset(&m, 0xAB, sizeof(m)); /* every field must be set by the builder */
    fs_ui_build_model(v, &m);
    return m;
}

static void test_pills_english(void)
{
    fs_ui_view v = base(FS_LANG_EN);
    fs_ui_model m = build(&v);
    CHECK_EQ_INT(m.cards[0].status, FS_UI_UNKNOWN);
    CHECK_EQ_STR(m.cards[0].status_text, "Not checked");

    v.comps[0].status = FS_UV_UP_TO_DATE;
    v.comps[1].status = FS_UV_UPDATE;
    v.comps[1].latest_version_known = true;
    m = build(&v);
    CHECK_EQ_INT(m.cards[0].status, FS_UI_UP_TO_DATE);
    CHECK_EQ_STR(m.cards[0].status_text, "Up to date");
    CHECK_EQ_INT(m.cards[1].status, FS_UI_UPDATE_AVAILABLE);
    CHECK_EQ_STR(m.cards[1].status_text, "Update available");

    v.comps[1].latest_version_known = false;
    m = build(&v);
    CHECK_EQ_INT(m.cards[1].status, FS_UI_UPDATE_AVAILABLE);
    CHECK_EQ_STR(m.cards[1].status_text, "Unknown version");

    v.comps[0].status = FS_UV_DOWNLOADED;
    v.comps[1].status = FS_UV_ERROR;
    m = build(&v);
    CHECK_EQ_INT(m.cards[0].status, FS_UI_DOWNLOADED);
    CHECK_EQ_STR(m.cards[0].status_text, "Downloaded");
    CHECK_EQ_INT(m.cards[1].status, FS_UI_ERROR);
    CHECK_EQ_STR(m.cards[1].status_text, "Error");

    v.comps[0].enabled = false;
    v.comps[0].status = FS_UV_UPDATE; /* stale status of a disabled component must not show */
    m = build(&v);
    CHECK_EQ_INT(m.cards[0].status, FS_UI_UNKNOWN);
    CHECK_EQ_STR(m.cards[0].status_text, "Disabled");
}

static void test_pills_spanish(void)
{
    fs_ui_view v = base(FS_LANG_ES);
    fs_ui_model m = build(&v);
    CHECK_EQ_STR(m.cards[0].status_text, "Sin comprobar");
    v.comps[0].status = FS_UV_UP_TO_DATE;
    v.comps[1].status = FS_UV_UPDATE;
    v.comps[1].latest_version_known = true;
    m = build(&v);
    CHECK_EQ_STR(m.cards[0].status_text, "Al día");
    CHECK_EQ_STR(m.cards[1].status_text, "Actualización disponible");
    v.comps[1].latest_version_known = false;
    CHECK_EQ_STR(build(&v).cards[1].status_text, "Versión desconocida");
    v.comps[0].status = FS_UV_DOWNLOADED;
    v.comps[1].status = FS_UV_ERROR;
    m = build(&v);
    CHECK_EQ_STR(m.cards[0].status_text, "Descargada");
    CHECK_EQ_STR(m.cards[1].status_text, "Error");
    v.comps[0].enabled = false;
    CHECK_EQ_STR(build(&v).cards[0].status_text, "Desactivado");
}

static void test_fields(void)
{
    fs_ui_view v = base(FS_LANG_EN);
    fs_ui_model m = build(&v);
    CHECK_EQ_STR(m.cards[0].title, "Luma3DS");
    CHECK_EQ_STR(m.cards[0].fields[0].label, "Running");
    CHECK_EQ_STR(m.cards[0].fields[0].value, "—");
    CHECK_EQ_STR(m.cards[0].fields[1].label, "On the SD");
    CHECK_EQ_STR(m.cards[0].fields[1].value, "—");
    CHECK_EQ_STR(m.cards[0].fields[2].label, "Latest");
    CHECK_EQ_STR(m.cards[0].fields[2].value, "—");
    CHECK_EQ_STR(m.cards[1].title, "GodMode9");
    CHECK_EQ_STR(m.cards[1].fields[0].label, "On the SD");
    CHECK_EQ_STR(m.cards[1].fields[1].label, "Latest");
    CHECK_EQ_STR(m.cards[1].fields[2].label, "Folder gm9/");
    CHECK_EQ_STR(m.cards[1].fields[2].value, "—");

    v.luma_running = "v13.4";
    v.comps[0].have_sd = true;
    v.comps[0].sd_version = "v13.5";
    v.comps[0].checked = true;
    v.comps[0].latest_tag = "v13.6";
    v.comps[1].have_sd = true;
    v.comps[1].sd_version = "v2.2.2";
    v.comps[1].checked = true;
    v.comps[1].latest_tag = "v2.2.3";
    v.comps[1].folder_files = 21;
    m = build(&v);
    CHECK_EQ_STR(m.cards[0].fields[0].value, "v13.4");
    CHECK_EQ_STR(m.cards[0].fields[1].value, "v13.5");
    CHECK_EQ_STR(m.cards[0].fields[2].value, "v13.6");
    CHECK_EQ_STR(m.cards[1].fields[0].value, "v2.2.2");
    CHECK_EQ_STR(m.cards[1].fields[1].value, "v2.2.3");
    CHECK_EQ_STR(m.cards[1].fields[2].value, "21 files");

    /* have_sd false wins over a stale string; checked false wins over a stale tag */
    v.comps[0].have_sd = false;
    v.comps[0].checked = false;
    m = build(&v);
    CHECK_EQ_STR(m.cards[0].fields[1].value, "—");
    CHECK_EQ_STR(m.cards[0].fields[2].value, "—");

    v.lang = FS_LANG_ES;
    m = build(&v);
    CHECK_EQ_STR(m.cards[0].fields[0].label, "En ejecución");
    CHECK_EQ_STR(m.cards[0].fields[1].label, "En la SD");
    CHECK_EQ_STR(m.cards[0].fields[2].label, "Última");
    CHECK_EQ_STR(m.cards[1].fields[2].label, "Carpeta gm9/");
    CHECK_EQ_STR(m.cards[1].fields[2].value, "21 archivos");
}

static void test_disabled_component_fields(void)
{
    fs_ui_view v = base(FS_LANG_EN);
    v.comps[1].enabled = false;
    v.comps[1].have_sd = true;
    v.comps[1].sd_version = "v2.2.2";
    fs_ui_model m = build(&v);
    CHECK_EQ_STR(m.cards[1].fields[0].value, "—");
    CHECK_EQ_STR(m.cards[1].fields[1].value, "—");
    CHECK_EQ_STR(m.cards[1].note, "");
    v.comps[1].status = FS_UV_ERROR; /* stale error or download of a disabled component: no note */
    v.comps[1].error = "old error";
    CHECK_EQ_STR(build(&v).cards[1].note, "");
    v.comps[1].status = FS_UV_DOWNLOADED;
    CHECK_EQ_STR(build(&v).cards[1].note, "");
}

static void test_notes(void)
{
    fs_ui_view v = base(FS_LANG_EN);
    fs_ui_model m = build(&v);
    CHECK_EQ_STR(m.cards[0].note, ""); /* no placeholder until milestone 6 */
    CHECK_EQ_STR(m.cards[1].note, "");

    v.comps[0].status = FS_UV_UP_TO_DATE;
    v.comps[1].status = FS_UV_UPDATE;
    m = build(&v);
    CHECK_EQ_STR(m.cards[0].note, "");
    CHECK_EQ_STR(m.cards[1].note, "");

    v.comps[0].status = FS_UV_DOWNLOADED;
    v.comps[1].status = FS_UV_ERROR;
    v.comps[1].error = "GitHub answered HTTP 403.";
    m = build(&v);
    CHECK_EQ_STR(m.cards[0].note, "Downloaded and verified in tmp/");
    CHECK(m.cards[0].note_ok);
    CHECK_EQ_STR(m.cards[1].note, "GitHub answered HTTP 403.");
    CHECK(!m.cards[1].note_ok);

    v.comps[1].error = NULL;
    CHECK_EQ_STR(build(&v).cards[1].note, "Error");
    v.comps[1].error = "";
    CHECK_EQ_STR(build(&v).cards[1].note, "Error");

    v.lang = FS_LANG_ES;
    v.comps[1].error = "GitHub respondió HTTP 403.";
    m = build(&v);
    CHECK_EQ_STR(m.cards[0].note, "Descargado y verificado en tmp/");
    CHECK_EQ_STR(m.cards[1].note, "GitHub respondió HTTP 403.");
}

static void expect_actions(const fs_ui_model *m, bool a, bool x, bool y, bool l)
{
    CHECK_EQ_INT(m->action_enabled[FS_UI_ACT_CHECK], a);
    CHECK_EQ_INT(m->action_enabled[FS_UI_ACT_UPDATE_LUMA], x);
    CHECK_EQ_INT(m->action_enabled[FS_UI_ACT_SYNC_CTRNAND], y);
    CHECK_EQ_INT(m->action_enabled[FS_UI_ACT_UPDATE_GM9], l);
}

static void test_actions(void)
{
    fs_ui_view v = base(FS_LANG_EN);
    expect_actions((fs_ui_model[]){build(&v)}, true, false, false, false);

    v.comps[0].status = FS_UV_UPDATE;
    expect_actions((fs_ui_model[]){build(&v)}, true, true, false, false);
    v.comps[1].status = FS_UV_UPDATE;
    expect_actions((fs_ui_model[]){build(&v)}, true, true, false, true);

    v.comps[0].status = FS_UV_UP_TO_DATE;
    expect_actions((fs_ui_model[]){build(&v)}, true, false, false, true);
    v.comps[1].status = FS_UV_DOWNLOADED; /* already downloaded: not offered again */
    expect_actions((fs_ui_model[]){build(&v)}, true, false, false, false);
    v.comps[1].status = FS_UV_ERROR;
    expect_actions((fs_ui_model[]){build(&v)}, true, false, false, false);

    /* a disabled component never offers its download */
    v.comps[0].status = FS_UV_UPDATE;
    v.comps[0].enabled = false;
    expect_actions((fs_ui_model[]){build(&v)}, true, false, false, false);
    v.comps[0].enabled = true;
    v.comps[0].status = FS_UV_UP_TO_DATE;
    v.comps[1].status = FS_UV_UPDATE;
    v.comps[1].enabled = false;
    expect_actions((fs_ui_model[]){build(&v)}, true, false, false, false);
    v.comps[1].enabled = true;
    v.comps[1].status = FS_UV_ERROR;
    v.comps[0].status = FS_UV_UPDATE;

    /* config or network down: no check */
    v.can_check = false;
    expect_actions((fs_ui_model[]){build(&v)}, false, true, false, false);
    v.can_check = true;

    /* busy: nothing at all, even with updates pending */
    v.comps[1].status = FS_UV_UPDATE;
    v.busy = true;
    expect_actions((fs_ui_model[]){build(&v)}, false, false, false, false);
    v.busy = false;

    /* Y (sync SD to CTRNAND) stays off until milestone 6, whatever the state */
    v.comps[0].status = FS_UV_DOWNLOADED;
    v.comps[0].have_sd = true;
    v.comps[0].sd_version = "v13.5";
    CHECK_EQ_INT(build(&v).action_enabled[FS_UI_ACT_SYNC_CTRNAND], 0);
}

/* ---- CTRNAND line and the Y action (milestone 6) ---- */
static void test_ctrnand_note_and_sync_action(void)
{
    fs_ui_view v = base(FS_LANG_EN);
    fs_ui_model m = build(&v);
    CHECK_EQ_STR(m.cards[0].note, ""); /* nothing read yet: no line */
    CHECK_EQ_INT(m.action_enabled[FS_UI_ACT_SYNC_CTRNAND], 0);

    v.comps[0].ctrnand = "CTRNAND: same as SD";
    v.comps[0].ctrnand_ok = true;
    v.comps[1].ctrnand = "CTRNAND: differs from SD";
    v.comps[1].ctrnand_ok = false;
    v.comps[1].status = FS_UV_DOWNLOADED; /* the pill says downloaded; the line is the CTRNAND one */
    m = build(&v);
    CHECK_EQ_STR(m.cards[0].note, "CTRNAND: same as SD");
    CHECK_EQ_INT(m.cards[0].note_ok, 1);
    CHECK_EQ_STR(m.cards[1].note, "CTRNAND: differs from SD");
    CHECK_EQ_INT(m.cards[1].note_ok, 0);

    v.comps[0].status = FS_UV_ERROR; /* an error wins over the CTRNAND line */
    v.comps[0].error = "no network";
    m = build(&v);
    CHECK_EQ_STR(m.cards[0].note, "no network");

    v.comps[1].enabled = false; /* a disabled component shows no line */
    m = build(&v);
    CHECK_EQ_STR(m.cards[1].note, "");

    v = base(FS_LANG_EN);
    v.sync_offered = true;
    m = build(&v);
    CHECK_EQ_INT(m.action_enabled[FS_UI_ACT_SYNC_CTRNAND], 1);
    v.busy = true;
    m = build(&v);
    CHECK_EQ_INT(m.action_enabled[FS_UI_ACT_SYNC_CTRNAND], 0);
    v.busy = false;
    v.page = 1; /* on the Apps page Y is the Universal-DB search, whatever the sync says */
    v.browser_on = false;
    m = build(&v);
    CHECK_EQ_INT(m.action_enabled[FS_UI_ACT_SYNC_CTRNAND], 0);
}

static void test_footer(void)
{
    fs_ui_view v = base(FS_LANG_EN);
    CHECK_EQ_STR(build(&v).footer, "Not checked yet");
    v.rate_remaining = 58;
    CHECK_EQ_STR(build(&v).footer, "Not checked yet  —  GitHub: 58 requests left");
    v.minutes_since_check = 1;
    CHECK_EQ_STR(build(&v).footer, "Checked 1 min ago  —  GitHub: 58 requests left");
    v.minutes_since_check = 0;
    CHECK_EQ_STR(build(&v).footer, "Checked just now  —  GitHub: 58 requests left");
    v.minutes_since_check = 59;
    CHECK_EQ_STR(build(&v).footer, "Checked 59 min ago  —  GitHub: 58 requests left");
    v.minutes_since_check = 125;
    CHECK_EQ_STR(build(&v).footer, "Checked 2 h ago  —  GitHub: 58 requests left");
    v.rate_remaining = -1;
    CHECK_EQ_STR(build(&v).footer, "Checked 2 h ago");
    v.rate_remaining = 0;
    CHECK_EQ_STR(build(&v).footer, "Checked 2 h ago  —  GitHub: 0 requests left");

    v = base(FS_LANG_ES);
    CHECK_EQ_STR(build(&v).footer, "Aún sin comprobar");
    v.rate_remaining = 58;
    v.minutes_since_check = 1;
    CHECK_EQ_STR(build(&v).footer, "Comprobado hace 1 min  —  GitHub: 58 consultas libres");
    v.minutes_since_check = 0;
    CHECK_EQ_STR(build(&v).footer, "Comprobado ahora mismo  —  GitHub: 58 consultas libres");
    v.minutes_since_check = 180;
    CHECK_EQ_STR(build(&v).footer, "Comprobado hace 3 h  —  GitHub: 58 consultas libres");
}

static void test_header_and_passthrough(void)
{
    fs_ui_view v = base(FS_LANG_ES);
    v.charging = true;
    v.message = "Hola";
    v.message_is_error = true;
    fs_ui_model m = build(&v);
    CHECK_EQ_INT(m.lang, 1);
    CHECK_EQ_STR(m.version, "v0.2.0");
    CHECK_EQ_INT(m.battery_percent, 80);
    CHECK(m.charging);
    CHECK_EQ_INT(m.wifi_bars, 2);
    CHECK_EQ_STR(m.message, "Hola");
    CHECK(m.message_is_error);
    CHECK_EQ_INT(m.progress_permille, -1);
    CHECK_EQ_STR(m.progress_label, "");

    v = base(FS_LANG_EN);
    v.version = "d8b149f-dirty"; /* a git describe: no "v" invented in front of it */
    CHECK_EQ_STR(build(&v).version, "d8b149f-dirty");
    v.version = "v0.3.0";
    CHECK_EQ_STR(build(&v).version, "v0.3.0");
    v.version = NULL;
    CHECK_EQ_STR(build(&v).version, "");

    v.battery_percent = -1;
    v.wifi_bars = -1;
    m = build(&v);
    CHECK_EQ_INT(m.battery_percent, -1);
    CHECK_EQ_INT(m.wifi_bars, -1);
    v.battery_percent = 250;
    v.wifi_bars = 9;
    m = build(&v);
    CHECK_EQ_INT(m.battery_percent, 100);
    CHECK_EQ_INT(m.wifi_bars, 3);
    v.battery_percent = -7;
    v.wifi_bars = -7;
    m = build(&v);
    CHECK_EQ_INT(m.battery_percent, -1);
    CHECK_EQ_INT(m.wifi_bars, -1);
    CHECK_EQ_INT(build(&(fs_ui_view){.lang = (fs_lang)7, .version = "1"}).lang, 0); /* only 0 / 1 */
}

static void test_progress(void)
{
    fs_ui_view v = base(FS_LANG_EN);
    v.busy = true;
    v.progress_permille = 360;
    v.progress_label = "Downloading GodMode9… 1.2 / 3.4 MB";
    fs_ui_model m = build(&v);
    CHECK_EQ_INT(m.progress_permille, 360);
    CHECK_EQ_STR(m.progress_label, "Downloading GodMode9… 1.2 / 3.4 MB");
    v.progress_permille = 5000;
    CHECK_EQ_INT(build(&v).progress_permille, 1000);
    v.progress_permille = -50;
    CHECK_EQ_INT(build(&v).progress_permille, -1);
    v.progress_permille = 0;
    CHECK_EQ_INT(build(&v).progress_permille, 0);
}

static void test_progress_spinner_hint(void)
{
    fs_ui_view v = base(FS_LANG_EN);
    v.busy = true;
    v.progress_permille = 285;
    v.progress_spinner = true;
    v.progress_hint = "B: cancel";
    fs_ui_model m = build(&v);
    CHECK(m.progress_spinner);
    CHECK_EQ_STR(m.progress_hint, "B: cancel");
    v.progress_spinner = false;
    v.progress_hint = NULL;
    m = build(&v);
    CHECK(!m.progress_spinner);
    CHECK_EQ_STR(m.progress_hint, "");
}

static void test_truncation(void)
{
    fs_ui_view v = base(FS_LANG_EN);
    char longtag[200], longerr[400];
    memset(longtag, 'v', sizeof(longtag) - 1);
    longtag[sizeof(longtag) - 1] = '\0';
    /* "é" is 2 bytes: an odd cut point would split it */
    for (size_t i = 0; i + 1 < sizeof(longerr) - 1; i += 2)
        memcpy(longerr + i, "é", 2);
    longerr[sizeof(longerr) - 1] = '\0';
    v.comps[0].checked = true;
    v.comps[0].latest_tag = longtag;
    v.comps[0].have_sd = true;
    v.comps[0].sd_version = longtag;
    v.luma_running = longtag;
    v.comps[1].status = FS_UV_ERROR;
    v.comps[1].error = longerr;
    v.message = longerr;
    v.progress_permille = 10;
    v.progress_label = longerr;
    v.comps[0].title = longtag;
    fs_ui_model m = build(&v);
    CHECK_EQ_INT(strlen(m.cards[0].fields[2].value), sizeof(m.cards[0].fields[2].value) - 1);
    CHECK_EQ_INT(strlen(m.cards[0].fields[0].value), sizeof(m.cards[0].fields[0].value) - 1);
    CHECK_EQ_INT(strlen(m.cards[0].title), sizeof(m.cards[0].title) - 1);
    /* UTF-8 cuts: never half of an "é" (0xC3 0xA9) */
    const char *texts[] = {m.cards[1].note, m.message, m.progress_label};
    size_t caps[] = {sizeof(m.cards[1].note), sizeof(m.message), sizeof(m.progress_label)};
    for (int t = 0; t < 3; t++) {
        size_t n = strlen(texts[t]);
        CHECK(n > 0 && n < caps[t]);
        CHECK(n % 2 == 0);
        for (size_t i = 0; i + 1 < n; i += 2)
            CHECK((unsigned char)texts[t][i] == 0xC3 && (unsigned char)texts[t][i + 1] == 0xA9);
    }
    /* footer with the largest numbers: exact, hand-written (it fits; nothing is cut or overflows) */
    v.rate_remaining = 2147483647;
    v.minutes_since_check = 2147483647;
    CHECK_EQ_STR(build(&v).footer, "Checked 35791394 h ago  —  GitHub: 2147483647 requests left");
}

static void test_control_characters_become_spaces(void)
{
    fs_ui_view v = base(FS_LANG_EN);
    v.message = "line one\nline two\t!";
    v.comps[1].status = FS_UV_ERROR;
    v.comps[1].error = "bad\r\nthing";
    fs_ui_model m = build(&v);
    CHECK_EQ_STR(m.message, "line one line two !");
    CHECK_EQ_STR(m.cards[1].note, "bad  thing");
}

/* ---- Apps page ---- */

static fs_ui_view apps_view(fs_lang lang, int n)
{
    fs_ui_view v = base(lang);
    v.page = 1;
    v.napps = n;
    for (int i = 0; i < n && i < FS_UI_MAX_APPS; i++)
        v.apps[i] = (fs_uv_app){.enabled = true, .name = "App", .installed_tag = "", .latest_tag = ""};
    return v;
}

static void test_app_rows_english(void)
{
    fs_ui_view v = apps_view(FS_LANG_EN, 7);
    v.apps[0] = (fs_uv_app){.enabled = true, .name = "Anemone3DS", .status = FS_UV_APP_UNCHECKED, .present = true,
                            .installed_tag = "v3.0.0"};
    v.apps[1] = (fs_uv_app){.enabled = true, .name = "FBI", .status = FS_UV_APP_NOT_INSTALLED, .latest_tag = "2.6.1"};
    v.apps[2] = (fs_uv_app){.enabled = true, .name = "ftpd", .status = FS_UV_APP_UP_TO_DATE, .present = true,
                            .installed_tag = "v3.1", .latest_tag = "v3.1"};
    v.apps[3] = (fs_uv_app){.enabled = true, .name = "Checkpoint", .status = FS_UV_APP_UPDATE, .present = true,
                            .installed_tag = "v3.0.0", .latest_tag = "v3.0.1"};
    v.apps[4] = (fs_uv_app){.enabled = true, .name = "Mystery", .status = FS_UV_APP_UNKNOWN_VERSION, .present = true,
                            .installed_tag = "", .latest_tag = "v9"};
    v.apps[5] = (fs_uv_app){.enabled = true, .name = "Broken", .status = FS_UV_APP_ERROR, .error = "HTTP 404"};
    v.apps[6] = (fs_uv_app){.enabled = false, .name = "Off", .status = FS_UV_APP_UPDATE, .present = true,
                            .installed_tag = "v1", .latest_tag = "v2"};
    fs_ui_model m = build(&v);
    CHECK_EQ_INT(m.page, 1);
    CHECK_EQ_INT(m.napps, 7);
    CHECK_EQ_STR(m.apps[0].name, "Anemone3DS");
    CHECK_EQ_INT(m.apps[0].status, FS_UI_UNKNOWN);
    CHECK_EQ_STR(m.apps[0].status_text, "Not checked");
    CHECK_EQ_STR(m.apps[0].versions, "");
    CHECK_EQ_INT(m.apps[1].status, FS_UI_UNKNOWN);
    CHECK_EQ_STR(m.apps[1].status_text, "Not installed");
    CHECK_EQ_STR(m.apps[1].versions, "Latest 2.6.1");
    CHECK_EQ_INT(m.apps[2].status, FS_UI_UP_TO_DATE);
    CHECK_EQ_STR(m.apps[2].status_text, "Up to date");
    CHECK_EQ_STR(m.apps[2].versions, "Installed v3.1  Latest v3.1");
    CHECK_EQ_INT(m.apps[3].status, FS_UI_UPDATE_AVAILABLE);
    CHECK_EQ_STR(m.apps[3].status_text, "Update available");
    CHECK_EQ_STR(m.apps[3].versions, "Installed v3.0.0  Latest v3.0.1");
    CHECK_EQ_INT(m.apps[4].status, FS_UI_UPDATE_AVAILABLE);
    CHECK_EQ_STR(m.apps[4].status_text, "Version unknown");
    CHECK_EQ_STR(m.apps[4].versions, "Installed ?  Latest v9");
    CHECK_EQ_INT(m.apps[5].status, FS_UI_ERROR);
    CHECK_EQ_STR(m.apps[5].status_text, "Error");
    CHECK_EQ_STR(m.apps[5].versions, "HTTP 404");
    CHECK_EQ_INT(m.apps[6].status, FS_UI_UNKNOWN);
    CHECK_EQ_STR(m.apps[6].status_text, "Disabled");
    CHECK_EQ_STR(m.apps[6].versions, "—");
    CHECK(m.apps[6].dimmed);
    CHECK(!m.apps[0].dimmed);
}

static void test_app_rows_spanish(void)
{
    fs_ui_view v = apps_view(FS_LANG_ES, 5);
    v.apps[0].status = FS_UV_APP_NOT_INSTALLED;
    v.apps[1].status = FS_UV_APP_UP_TO_DATE;
    v.apps[2].status = FS_UV_APP_UPDATE;
    v.apps[3].status = FS_UV_APP_UNKNOWN_VERSION;
    v.apps[4].enabled = false;
    fs_ui_model m = build(&v);
    CHECK_EQ_STR(m.apps[0].status_text, "No instalada");
    CHECK_EQ_STR(m.apps[1].status_text, "Al día");
    CHECK_EQ_STR(m.apps[2].status_text, "Actualización disponible");
    CHECK_EQ_STR(m.apps[3].status_text, "Versión desconocida");
    CHECK_EQ_STR(m.apps[4].status_text, "Desactivado");
    v.apps[0].status = FS_UV_APP_UNCHECKED;
    CHECK_EQ_STR(build(&v).apps[0].status_text, "Sin comprobar");
    v.apps[0].status = FS_UV_APP_ERROR;
    v.apps[0].error = NULL;
    CHECK_EQ_STR(build(&v).apps[0].versions, "Error");
    v.apps[0].status = FS_UV_APP_UP_TO_DATE;
    v.apps[0].present = true;
    v.apps[0].installed_tag = "v3.1";
    v.apps[0].latest_tag = "v3.1";
    CHECK_EQ_STR(build(&v).apps[0].versions, "Instalada v3.1  Última v3.1");
    v.apps[0].status = FS_UV_APP_NOT_INSTALLED;
    v.apps[0].present = false;
    v.apps[0].latest_tag = "2.6.1";
    CHECK_EQ_STR(build(&v).apps[0].versions, "Última 2.6.1");
}

static void expect_x(const fs_ui_view *v, bool enabled, const char *l1, const char *l2)
{
    fs_ui_model m = build(v);
    CHECK_EQ_INT(m.action_enabled[FS_UI_ACT_UPDATE_LUMA], enabled);
    CHECK_EQ_STR(m.install_line1, l1);
    CHECK_EQ_STR(m.install_line2, l2);
}

static void test_app_install_rules(void)
{
    fs_ui_view v = apps_view(FS_LANG_EN, 3);
    v.apps[0].name = "Anemone3DS";
    v.apps[1].name = "FBI";
    v.apps[2].name = "ftpd";
    fs_uv_app_status offered[] = {FS_UV_APP_NOT_INSTALLED, FS_UV_APP_UPDATE, FS_UV_APP_UNKNOWN_VERSION};
    for (int i = 0; i < 3; i++) {
        v.apps[0].status = offered[i];
        expect_x(&v, true, i == 0 ? "Install" : "Update", "Anemone3DS");
    }
    /* not offered: unchecked, up to date, error */
    v.apps[0].status = FS_UV_APP_UP_TO_DATE;
    expect_x(&v, false, "Update", "Anemone3DS");
    v.apps[0].status = FS_UV_APP_UNCHECKED;
    CHECK_EQ_INT(build(&v).action_enabled[FS_UI_ACT_UPDATE_LUMA], 0);
    v.apps[0].status = FS_UV_APP_ERROR;
    CHECK_EQ_INT(build(&v).action_enabled[FS_UI_ACT_UPDATE_LUMA], 0);
    /* a disabled app is never installed */
    v.apps[0].status = FS_UV_APP_UPDATE;
    v.apps[0].enabled = false;
    CHECK_EQ_INT(build(&v).action_enabled[FS_UI_ACT_UPDATE_LUMA], 0);
    v.apps[0].enabled = true;
    /* the selected app decides */
    v.apps[1].status = FS_UV_APP_NOT_INSTALLED;
    v.app_selected = 1;
    expect_x(&v, true, "Install", "FBI");
    v.app_selected = 2; /* ftpd: unchecked */
    CHECK_EQ_INT(build(&v).action_enabled[FS_UI_ACT_UPDATE_LUMA], 0);
    /* busy */
    v.app_selected = 1;
    v.busy = true;
    CHECK_EQ_INT(build(&v).action_enabled[FS_UI_ACT_UPDATE_LUMA], 0);
    v.busy = false;
    /* A = check; Y and L are off on this page even with firmware updates pending */
    v.comps[1].status = FS_UV_UPDATE;
    fs_ui_model m = build(&v);
    CHECK_EQ_INT(m.action_enabled[FS_UI_ACT_CHECK], 1);
    CHECK_EQ_INT(m.action_enabled[FS_UI_ACT_SYNC_CTRNAND], 0);
    CHECK_EQ_INT(m.action_enabled[FS_UI_ACT_UPDATE_GM9], 0);
    v.can_check = false;
    CHECK_EQ_INT(build(&v).action_enabled[FS_UI_ACT_CHECK], 0);
    /* no apps at all: nothing to install */
    v = apps_view(FS_LANG_EN, 0);
    expect_x(&v, false, "Install", "—");
    /* on the firmware page X is still Luma's download, never an app */
    v = apps_view(FS_LANG_EN, 1);
    v.page = 0;
    v.apps[0].status = FS_UV_APP_UPDATE;
    CHECK_EQ_INT(build(&v).action_enabled[FS_UI_ACT_UPDATE_LUMA], 0);
}

static void test_app_selection_and_scroll(void)
{
    fs_ui_view v = apps_view(FS_LANG_EN, 8);
    v.app_selected = 6;
    v.app_scroll = 0;
    fs_ui_model m = build(&v);
    CHECK_EQ_INT(m.app_selected, 6);
    CHECK_EQ_INT(m.app_scroll, 2);
    v.app_selected = 99;
    m = build(&v);
    CHECK_EQ_INT(m.app_selected, 7);
    CHECK_EQ_INT(m.app_scroll, 3);
    v.app_selected = -3;
    v.app_scroll = 3;
    m = build(&v);
    CHECK_EQ_INT(m.app_selected, 0);
    CHECK_EQ_INT(m.app_scroll, 0);
    v = apps_view(FS_LANG_EN, 0);
    v.app_selected = 4;
    m = build(&v);
    CHECK_EQ_INT(m.app_selected, 0);
    CHECK_EQ_INT(m.app_scroll, 0);
    CHECK_EQ_INT(m.napps, 0);
    /* more apps than the model holds: clamped */
    v = apps_view(FS_LANG_EN, FS_UI_MAX_APPS);
    CHECK_EQ_INT(build(&v).napps, FS_UI_MAX_APPS);
    CHECK_EQ_INT(FS_UI_MAX_APPS, 64);
    v.napps = FS_UI_MAX_APPS + 30;
    CHECK_EQ_INT(build(&v).napps, FS_UI_MAX_APPS);
    v.napps = -5;
    CHECK_EQ_INT(build(&v).napps, 0);
}

static void test_apps_notice(void)
{
    fs_ui_view v = apps_view(FS_LANG_EN, 0);
    fs_ui_model m = build(&v);
    CHECK_EQ_STR(m.apps_notice[0], "No apps yet");
    CHECK_EQ_STR(m.apps_notice[1], "Copy apps.ini to sdmc:/3ds/firmsync/ — example in the README");
    v.lang = FS_LANG_ES;
    m = build(&v);
    CHECK_EQ_STR(m.apps_notice[0], "Aún no hay apps");
    CHECK_EQ_STR(m.apps_notice[1], "Copia apps.ini a sdmc:/3ds/firmsync/ — hay un ejemplo en el README");
    v.lang = FS_LANG_EN;
    v.apps_error = "apps.ini, line 5: unknown key";
    m = build(&v);
    CHECK_EQ_STR(m.apps_notice[0], "apps.ini has an error");
    CHECK_EQ_STR(m.apps_notice[1], "apps.ini, line 5: unknown key");
    v.lang = FS_LANG_ES;
    CHECK_EQ_STR(build(&v).apps_notice[0], "apps.ini tiene un error");
    v.apps_error = "";
    CHECK_EQ_STR(build(&v).apps_notice[0], "Aún no hay apps");
    /* with apps listed there is no notice */
    v = apps_view(FS_LANG_EN, 2);
    m = build(&v);
    CHECK_EQ_STR(m.apps_notice[0], "");
    CHECK_EQ_STR(m.apps_notice[1], "");
}

static void test_app_truncation(void)
{
    fs_ui_view v = apps_view(FS_LANG_EN, 1);
    char longtag[100], longname[100];
    memset(longtag, 'v', sizeof(longtag) - 1);
    longtag[sizeof(longtag) - 1] = '\0';
    memset(longname, 'n', sizeof(longname) - 1);
    longname[sizeof(longname) - 1] = '\0';
    v.apps[0].name = longname;
    v.apps[0].status = FS_UV_APP_UPDATE;
    v.apps[0].present = true;
    v.apps[0].installed_tag = longtag;
    v.apps[0].latest_tag = longtag;
    fs_ui_model m = build(&v);
    CHECK_EQ_INT(strlen(m.apps[0].name), sizeof(m.apps[0].name) - 1);
    CHECK(strlen(m.apps[0].versions) < sizeof(m.apps[0].versions));
    CHECK(strlen(m.install_line2) == sizeof(m.install_line2) - 1);
}

static void test_install_confirm(void)
{
    char title[64], lines[3][FS_UI_CONFIRM_LINE_MAX];
    uint8_t sha[FS_SHA256_SIZE];
    for (int i = 0; i < FS_SHA256_SIZE; i++)
        sha[i] = (uint8_t)(0x10 + i);
    fs_ui_build_install_confirm(FS_LANG_EN, false, "Anemone3DS", "v3.0.1", "sdmc:/3ds/Anemone3DS.3dsx", "GitHub",
                                FS_UI_INTEGRITY_SHA256, sha, title, sizeof(title), lines);
    CHECK_EQ_STR(title, "Install Anemone3DS?");
    CHECK_EQ_STR(lines[0], "Anemone3DS v3.0.1");
    CHECK_EQ_STR(lines[1], "Path: sdmc:/3ds/Anemone3DS.3dsx");
    CHECK_EQ_STR(lines[2], "SHA-256 from GitHub: 10111213…2c2d2e2f");
    fs_ui_build_install_confirm(FS_LANG_EN, true, "FBI", "2.6.1", "sdmc:/3ds/FBI.3dsx", "GitHub", FS_UI_INTEGRITY_SIZE, sha,
                                title, sizeof(title), lines);
    CHECK_EQ_STR(title, "Update FBI?");
    CHECK_EQ_STR(lines[2], "GitHub: size only, no checksum");
    fs_ui_build_install_confirm(FS_LANG_EN, false, "NetPass", "v2.1.4", "sdmc:/3ds/NetPass.3dsx", "GitLab", FS_UI_INTEGRITY_TLS,
                                sha, title, sizeof(title), lines);
    CHECK_EQ_STR(lines[2], "GitLab: no size or checksum, TLS only");
    fs_ui_build_install_confirm(FS_LANG_EN, false, "Checkpoint", "v5.3.0", "sdmc:/3ds/Checkpoint.3dsx", "Universal-DB",
                                FS_UI_INTEGRITY_SIZE, sha, title, sizeof(title), lines);
    CHECK_EQ_STR(lines[2], "Universal-DB: size only, no checksum");
    fs_ui_build_install_confirm(FS_LANG_ES, false, "FBI", "2.6.1", "sdmc:/3ds/FBI.3dsx", "GitHub", FS_UI_INTEGRITY_SHA256, sha,
                                title, sizeof(title), lines);
    CHECK_EQ_STR(title, "¿Instalar FBI?");
    CHECK_EQ_STR(lines[1], "Ruta: sdmc:/3ds/FBI.3dsx");
    CHECK_EQ_STR(lines[2], "SHA-256 de GitHub: 10111213…2c2d2e2f");
    fs_ui_build_install_confirm(FS_LANG_ES, true, "FBI", "2.6.1", "sdmc:/3ds/FBI.3dsx", "Codeberg", FS_UI_INTEGRITY_SIZE, sha,
                                title, sizeof(title), lines);
    CHECK_EQ_STR(title, "¿Actualizar FBI?");
    CHECK_EQ_STR(lines[2], "Codeberg: solo tamaño, sin suma de comprobación");
    fs_ui_build_install_confirm(FS_LANG_ES, true, "FBI", "2.6.1", "sdmc:/3ds/FBI.3dsx", "GitLab", FS_UI_INTEGRITY_TLS, sha,
                                title, sizeof(title), lines);
    CHECK_EQ_STR(lines[2], "GitLab: sin tamaño ni suma, solo TLS");
    /* long values are cut and NULLs tolerated */
    char longpath[300];
    memset(longpath, 'p', sizeof(longpath) - 1);
    longpath[sizeof(longpath) - 1] = '\0';
    fs_ui_build_install_confirm(FS_LANG_EN, false, NULL, NULL, longpath, NULL, FS_UI_INTEGRITY_SHA256, NULL, title, 8, lines);
    CHECK_EQ_INT(strlen(title), 7);
    CHECK_EQ_INT(strlen(lines[1]), FS_UI_CONFIRM_LINE_MAX - 1);
    CHECK_EQ_STR(lines[0], " ");
}

static void test_app_confirm_cia(void)
{
    char title[48], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    uint8_t sha[FS_SHA256_SIZE];
    for (int i = 0; i < FS_SHA256_SIZE; i++)
        sha[i] = (uint8_t)(0x10 + i);
    /* a CIA from GitHub, both formats */
    fs_ui_app_confirm c = {0};
    c.update = false;
    c.name = "Checkpoint";
    c.tag = "v5.3.0";
    c.path = "sdmc:/3ds/Checkpoint.3dsx";
    c.site = "GitHub";
    c.integrity = FS_UI_INTEGRITY_SHA256;
    c.sha256 = sha;
    c.has_cia = true;
    c.title_id = 0x000400000BCFFF00ull;
    c.title_version = 5168; /* 5<<10 | 3<<4 | 0 */
    c.cia_size = 2646976;   /* 2.52 MiB: shown 2.5 MiB */
    c.cia_integrity = FS_UI_INTEGRITY_SHA256;
    c.cia_sha256 = sha;
    int n = fs_ui_build_app_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_INT(n, 6);
    CHECK_EQ_STR(title, "Install Checkpoint?");
    CHECK_EQ_STR(lines[0], "Checkpoint v5.3.0");
    CHECK_EQ_STR(lines[1], "Path: sdmc:/3ds/Checkpoint.3dsx");
    CHECK_EQ_STR(lines[2], "CIA: title 000400000bcfff00, version 5.3.0");
    CHECK_EQ_STR(lines[3], "CIA size: 2.5 MiB; contents match their TMD hash");
    CHECK_EQ_STR(lines[4], ".3dsx: SHA-256 from GitHub: 10111213…2c2d2e2f");
    CHECK_EQ_STR(lines[5], "CIA: SHA-256 from GitHub: 10111213…2c2d2e2f");
    /* CIA only, from a site that gives a size only; an update, in Spanish */
    c.path = NULL;
    c.update = true;
    c.site = "Codeberg";
    c.cia_integrity = FS_UI_INTEGRITY_SIZE;
    c.cia_size = 1307584; /* 1.24 MiB */
    n = fs_ui_build_app_confirm(FS_LANG_ES, &c, title, sizeof(title), lines);
    CHECK_EQ_INT(n, 4);
    CHECK_EQ_STR(title, "¿Actualizar Checkpoint?");
    CHECK_EQ_STR(lines[0], "Checkpoint v5.3.0");
    CHECK_EQ_STR(lines[1], "CIA: título 000400000bcfff00, versión 5.3.0");
    CHECK_EQ_STR(lines[2], "Tamaño del CIA: 1.2 MiB; el contenido coincide con el hash del TMD");
    CHECK_EQ_STR(lines[3], "CIA: Codeberg: solo tamaño, sin suma de comprobación");
    /* a .3dsx only: the old three lines, plus nothing */
    c.has_cia = false;
    c.integrity = FS_UI_INTEGRITY_SIZE;
    c.path = "sdmc:/3ds/X.3dsx";
    n = fs_ui_build_app_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_INT(n, 3);
    CHECK_EQ_STR(lines[1], "Path: sdmc:/3ds/X.3dsx");
    CHECK_EQ_STR(lines[2], "Codeberg: size only, no checksum");
    /* sizes: under 1 MiB in KiB; TLS only line */
    c.has_cia = true;
    c.path = NULL;
    c.cia_size = 524288 + 512; /* 512.5 KiB */
    c.cia_integrity = FS_UI_INTEGRITY_TLS;
    c.site = "GitLab";
    n = fs_ui_build_app_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(lines[2], "CIA size: 512 KiB; contents match their TMD hash");
    CHECK_EQ_STR(lines[3], "CIA: GitLab: no size or checksum, TLS only");
    c.cia_size = 64u * 1024 * 1024;
    n = fs_ui_build_app_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(lines[2], "CIA size: 64.0 MiB; contents match their TMD hash");
    c.cia_size = 0;
    n = fs_ui_build_app_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(lines[2], "CIA size: 0 KiB; contents match their TMD hash");
    CHECK_EQ_INT(n, 4);
    /* kept settings: one line after the rest, never past the last line */
    c.kept = "3ds/App/config.ini, luma/plugins/";
    n = fs_ui_build_app_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_INT(n, 5);
    CHECK_EQ_STR(lines[4], "Settings kept: 3ds/App/config.ini, luma/plugins/");
    n = fs_ui_build_app_confirm(FS_LANG_ES, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(lines[4], "Ajustes guardados: 3ds/App/config.ini, luma/plugins/");
    c.path = "sdmc:/3ds/X.3dsx";
    c.integrity = FS_UI_INTEGRITY_SIZE;
    c.extras = FS_UI_EXTRAS_PLAN;
    c.extras_files = 2;
    n = fs_ui_build_app_confirm(FS_LANG_EN, &c, title, sizeof(title), lines); /* 7 lines already: the kept line does not overflow */
    CHECK_EQ_INT(n, FS_UI_CONFIRM_MAX_LINES);
    c.kept = NULL;
    c.extras = FS_UI_EXTRAS_NONE;
    /* NULLs tolerated */
    fs_ui_app_confirm z = {0};
    n = fs_ui_build_app_confirm(FS_LANG_EN, &z, title, 8, lines);
    CHECK(n >= 1);
    CHECK_EQ_STR(lines[0], " ");
}

static void test_app_confirm_extras(void)
{
    char title[48], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    fs_ui_app_confirm c = {0};
    c.name = "Anemone3DS";
    c.tag = "v2.4.1";
    c.path = "sdmc:/3ds/Anemone3DS.3dsx";
    c.site = "GitHub";
    c.integrity = FS_UI_INTEGRITY_TLS;
    /* no extras folder: exactly the lines of before */
    int n = fs_ui_build_app_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_INT(n, 3);
    /* a plan: files to write and conflicts */
    c.extras = FS_UI_EXTRAS_PLAN;
    c.extras_files = 3;
    c.extras_replaced = 1;
    c.extras_conflicts = 1;
    n = fs_ui_build_app_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_INT(n, 4);
    CHECK_EQ_STR(lines[3], "Extras: 3 files, 1 replaces (old kept as .bak), 1 conflict");
    c.extras_files = 1;
    c.extras_replaced = 0;
    c.extras_conflicts = 0;
    fs_ui_build_app_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(lines[3], "Extras: 1 file, 0 replace (old kept as .bak), 0 conflicts");
    c.extras_files = 12;
    c.extras_replaced = 4;
    c.extras_conflicts = 2;
    fs_ui_build_app_confirm(FS_LANG_ES, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(lines[3], "Extras: 12 archivos, 4 reemplazan (viejo en .bak), 2 conflictos");
    c.extras_files = 2;
    c.extras_replaced = 1;
    c.extras_conflicts = 1;
    fs_ui_build_app_confirm(FS_LANG_ES, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(lines[3], "Extras: 2 archivos, 1 reemplaza (viejo en .bak), 1 conflicto");
    /* a plan with nothing to write: no line */
    c.extras_files = 0;
    c.extras_conflicts = 0;
    n = fs_ui_build_app_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_INT(n, 3);
    /* refused: the reason itself is the line */
    c.extras = FS_UI_EXTRAS_REFUSED;
    c.extras_error = "Extras: more than 64 files; nothing is copied.";
    n = fs_ui_build_app_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_INT(n, 4);
    CHECK_EQ_STR(lines[3], "Extras: more than 64 files; nothing is copied.");
    c.extras_error = NULL;
    n = fs_ui_build_app_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(lines[3], "Extras: not copied");
    /* with a CIA and a .3dsx the dialog now has seven lines */
    uint8_t sha[FS_SHA256_SIZE] = {0};
    c.extras = FS_UI_EXTRAS_PLAN;
    c.extras_files = 5;
    c.extras_replaced = 0;
    c.extras_conflicts = 0;
    c.has_cia = true;
    c.title_id = 0x000400000BCFFF00ull;
    c.title_version = 5168;
    c.cia_size = 1024 * 1024;
    c.cia_integrity = FS_UI_INTEGRITY_SIZE;
    c.cia_sha256 = sha;
    n = fs_ui_build_app_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_INT(n, 7);
    CHECK_EQ_INT(FS_UI_CONFIRM_MAX_LINES, 7);
    CHECK_EQ_STR(lines[6], "Extras: 5 files, 0 replace (old kept as .bak), 0 conflicts");
}

static void test_reinstall_confirm(void)
{
    char title[48], lines[5][FS_UI_CONFIRM_LINE_MAX];
    fs_ui_build_reinstall_confirm(FS_LANG_EN, "Checkpoint", 0x000400000BCFFF00ull, 5168, title, sizeof(title), lines);
    CHECK_EQ_STR(title, "Reinstall Checkpoint?");
    CHECK_EQ_STR(lines[0], "Installed: version 5.3.0 or newer.");
    CHECK_EQ_STR(lines[1], "Title ID 000400000bcfff00.");
    CHECK_EQ_STR(lines[2], "To reinstall it, the installed copy is removed first.");
    CHECK_EQ_STR(lines[3], "Data the app keeps in its system save would be lost.");
    CHECK_EQ_STR(lines[4], "FirmSync does not delete tickets.");
    fs_ui_build_reinstall_confirm(FS_LANG_ES, "Checkpoint", 0x000400000BCFFF00ull, 5168, title, sizeof(title), lines);
    CHECK_EQ_STR(title, "¿Reinstalar Checkpoint?");
    CHECK_EQ_STR(lines[0], "Instalada: versión 5.3.0 o más nueva.");
    CHECK_EQ_STR(lines[1], "ID del título 000400000bcfff00.");
    CHECK_EQ_STR(lines[2], "Para reinstalarlo se quita antes la copia instalada.");
    CHECK_EQ_STR(lines[3], "Los datos que la app guarda en su guardado de sistema se perderían.");
    CHECK_EQ_STR(lines[4], "FirmSync no borra tickets.");
    fs_ui_build_reinstall_confirm(FS_LANG_EN, NULL, 0, 0, title, 6, lines);
    CHECK_EQ_STR(title, "Reins"); /* 6 bytes with the NUL */
}

static void test_app_format_label(void)
{
    char buf[24];
    CHECK_EQ_STR(fs_ui_source_format_label("GitHub", false, true, buf, sizeof(buf)), "GitHub");
    CHECK_EQ_STR(fs_ui_source_format_label("GitHub", true, false, buf, sizeof(buf)), "GitHub CIA");
    CHECK_EQ_STR(fs_ui_source_format_label("GitHub", true, true, buf, sizeof(buf)), "GitHub 3DSX+CIA");
    CHECK_EQ_STR(fs_ui_source_format_label("Universal-DB", true, true, buf, sizeof(buf)), "Universal-DB 3DSX+CIA");
    CHECK_EQ_STR(fs_ui_source_format_label(NULL, true, true, buf, sizeof(buf)), "3DSX+CIA");
    CHECK_EQ_STR(fs_ui_source_format_label("Universal-DB", true, true, buf, 12), "Universal-D"); /* cut to the buffer */
}

static void test_app_source_label(void)
{
    fs_ui_view v = apps_view(FS_LANG_EN, 3);
    v.apps[0].source = "GitLab";
    v.apps[1].source = "Universal-DB";
    v.apps[2].source = NULL;
    fs_ui_model m = build(&v);
    CHECK_EQ_STR(m.apps[0].source, "GitLab");
    CHECK_EQ_STR(m.apps[1].source, "Universal-DB");
    CHECK_EQ_STR(m.apps[2].source, "");
    char longname[100];
    memset(longname, 's', sizeof(longname) - 1);
    longname[sizeof(longname) - 1] = '\0';
    v.apps[0].source = longname;
    m = build(&v);
    CHECK_EQ_INT(strlen(m.apps[0].source), sizeof(m.apps[0].source) - 1);
}

static void test_browser_buttons(void)
{
    fs_ui_view v = base(FS_LANG_EN);
    v.page = 1;
    fs_ui_model m = build(&v);
    CHECK(!m.action_enabled[FS_UI_ACT_SYNC_CTRNAND]); /* Y: off while the switch is off */
    CHECK(!m.action_enabled[FS_UI_ACT_UPDATE_GM9]);   /* L: nothing missing */
    CHECK(!m.browser_on);
    v.browser_on = true;
    v.nmissing = 2;
    m = build(&v);
    CHECK(m.action_enabled[FS_UI_ACT_SYNC_CTRNAND]);
    CHECK(m.action_enabled[FS_UI_ACT_UPDATE_GM9]);
    CHECK(m.browser_on);
    CHECK(!m.sound_on);
    v.sound_on = true;
    CHECK(build(&v).sound_on);
    v.sound_on = false;
    CHECK(!build(&v).sound_on);
    CHECK_EQ_INT(m.nmissing, 2);
    v.busy = true;
    m = build(&v);
    CHECK(!m.action_enabled[FS_UI_ACT_SYNC_CTRNAND]);
    CHECK(!m.action_enabled[FS_UI_ACT_UPDATE_GM9]);
    v.busy = false;
    v.can_check = false; /* no network: no search */
    m = build(&v);
    CHECK(!m.action_enabled[FS_UI_ACT_SYNC_CTRNAND]);
    v.can_check = true;
    v.page = 0; /* the firmware page keeps its own rules: Y stays off, L follows GodMode9 */
    m = build(&v);
    CHECK(!m.action_enabled[FS_UI_ACT_SYNC_CTRNAND]);
    CHECK(!m.action_enabled[FS_UI_ACT_UPDATE_GM9]);
    v.nmissing = -5;
    v.page = 1;
    m = build(&v);
    CHECK_EQ_INT(m.nmissing, 0);
    CHECK(!m.action_enabled[FS_UI_ACT_UPDATE_GM9]);
    /* L is also there with nothing missing, when installed apps have an update */
    v.nupdates = 3;
    m = build(&v);
    CHECK_EQ_INT(m.nupdates, 3);
    CHECK(m.action_enabled[FS_UI_ACT_UPDATE_GM9]);
    v.busy = true;
    CHECK(!build(&v).action_enabled[FS_UI_ACT_UPDATE_GM9]);
    v.busy = false;
    v.page = 0; /* the Firmware page's L is GodMode9's */
    CHECK(!build(&v).action_enabled[FS_UI_ACT_UPDATE_GM9]);
    v.page = 1;
    v.nupdates = -5;
    m = build(&v);
    CHECK_EQ_INT(m.nupdates, 0);
    CHECK(!m.action_enabled[FS_UI_ACT_UPDATE_GM9]);
}

static fs_ui_udb_entry anemone(void)
{
    fs_ui_udb_entry e = {.title = "Anemone3DS", .author = "Anemone3DS Team", .version = "v2.2.2", .has_3dsx = true, .has_cia = true,
                         .size_3dsx = 1024u * 1024u * 3 / 2, .size_cia = 800 * 1024, .description = "Theme manager for the 3DS, with BGM and shuffle."};
    return e;
}

static void test_udb_row(void)
{
    fs_ui_udb_entry e = anemone();
    fs_ui_app_row r;
    fs_ui_build_udb_row(FS_LANG_EN, &e, &r);
    CHECK_EQ_STR(r.name, "Anemone3DS");
    CHECK_EQ_STR(r.versions, "Anemone3DS Team  ·  v2.2.2");
    CHECK_EQ_STR(r.source, "3DSX+CIA");
    CHECK_EQ_STR(r.status_text, "");
    CHECK_EQ_INT(r.status, FS_UI_UNKNOWN);
    e.listed = true;
    e.has_3dsx = false;
    fs_ui_build_udb_row(FS_LANG_ES, &e, &r);
    CHECK_EQ_STR(r.status_text, "En tu lista");
    CHECK_EQ_INT(r.status, FS_UI_UP_TO_DATE);
    CHECK_EQ_STR(r.source, "CIA");
    e.has_3dsx = true;
    e.has_cia = false;
    e.author = NULL;
    e.version = "";
    fs_ui_build_udb_row(FS_LANG_EN, &e, &r);
    CHECK_EQ_STR(r.source, "3DSX");
    CHECK_EQ_STR(r.versions, "—");
}

static void test_udb_icon(void)
{
    fs_ui_udb_entry e = anemone();
    fs_ui_icon ic;
    e.icon_index = 12;
    e.color = 0x112233;
    e.has_color = true;
    e.title = "bullets";
    fs_ui_build_udb_icon(&e, &ic);
    CHECK(ic.shown);
    CHECK_EQ_INT(ic.index, 12);
    CHECK_EQ_INT(ic.rgb, 0x112233);
    CHECK_EQ_STR(ic.initial, "B");
    e.has_color = false;
    e.icon_index = -1;
    e.title = "3dscraft";
    fs_ui_build_udb_icon(&e, &ic);
    CHECK_EQ_INT(ic.index, -1);
    CHECK_EQ_INT(ic.rgb, 0x30406a);
    CHECK_EQ_STR(ic.initial, "3");
    e.title = "\xe3\x83\x8b\xe3\x83\xb3\xe3\x83\x86\xe3\x83\xb3\xe3\x83\x89\xe3\x83\xbc"; /* ニンテンドー */
    fs_ui_build_udb_icon(&e, &ic);
    CHECK_EQ_STR(ic.initial, "\xe3\x83\x8b");
    CHECK_EQ_INT(strlen(ic.initial), 3);
    e.title = "";
    fs_ui_build_udb_icon(&e, &ic);
    CHECK_EQ_STR(ic.initial, "?");
    e.title = NULL;
    fs_ui_build_udb_icon(&e, &ic);
    CHECK_EQ_STR(ic.initial, "?");
    e.title = "\xe3\x83"; /* a cut character is not drawn */
    fs_ui_build_udb_icon(&e, &ic);
    CHECK_EQ_STR(ic.initial, "?");
    /* the row carries it, and a row not from the browser has none */
    e = anemone();
    e.icon_index = 5;
    fs_ui_app_row r;
    fs_ui_build_udb_row(FS_LANG_EN, &e, &r);
    CHECK(r.icon.shown);
    CHECK_EQ_INT(r.icon.index, 5);
    CHECK_EQ_STR(r.icon.initial, "A");
    memset(&r, 0, sizeof r);
    CHECK(!r.icon.shown);
}

static void test_udb_entry_confirm(void)
{
    char title[64], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    fs_ui_udb_entry e = anemone();
    int n = fs_ui_build_udb_entry_confirm(FS_LANG_EN, &e, title, sizeof(title), lines);
    CHECK_EQ_STR(title, "Add Anemone3DS?");
    CHECK_EQ_INT(n, 5);
    CHECK_EQ_STR(lines[0], "By Anemone3DS Team   Version v2.2.2");
    CHECK_EQ_STR(lines[1], ".3dsx 1.5 MiB, .cia 800 KiB");
    CHECK_EQ_STR(lines[2], "Theme manager for the 3DS, with BGM and");
    CHECK_EQ_STR(lines[3], "shuffle.");
    CHECK_EQ_STR(lines[4], "Yes adds it to apps.ini, then asks to install.");
    n = fs_ui_build_udb_entry_confirm(FS_LANG_ES, &e, title, sizeof(title), lines);
    CHECK_EQ_STR(title, "¿Añadir Anemone3DS?");
    CHECK_EQ_STR(lines[0], "De Anemone3DS Team   Versión v2.2.2");
    CHECK_EQ_STR(lines[n - 1], "Sí lo añade a apps.ini y luego pide instalarlo.");

    /* a long description wraps on a space into two lines, the second one ending in an ellipsis when cut */
    e.description = "Aaaa bbbb cccc dddd eeee ffff gggg hhhh iiii jjjj kkkk llll mmmm nnnn oooo pppp qqqq rrrr ssss tttt uuuu vvvv wwww xxxx yyyy zzzz";
    n = fs_ui_build_udb_entry_confirm(FS_LANG_EN, &e, title, sizeof(title), lines);
    CHECK_EQ_INT(n, 5);
    CHECK_EQ_STR(lines[2], "Aaaa bbbb cccc dddd eeee ffff gggg hhhh iiii");
    CHECK(strlen(lines[3]) <= 44 + 3 && strstr(lines[3], "…") != NULL);
    CHECK(strncmp(lines[3], "jjjj kkkk", 9) == 0);

    /* no description, ambiguous formats, already listed */
    e.description = NULL;
    e.ambiguous = true;
    e.listed = true;
    n = fs_ui_build_udb_entry_confirm(FS_LANG_EN, &e, title, sizeof(title), lines);
    CHECK_EQ_STR(title, "Anemone3DS (in your list)");
    CHECK_EQ_INT(n, 3);
    CHECK(strstr(lines[2], "apps.ini") != NULL);

    /* a multi-byte description is never cut inside a character */
    e = anemone();
    e.description = "ééééééééééééééééééééééééééééééééééééééééééééééééééééééééééééééééééééééé";
    n = fs_ui_build_udb_entry_confirm(FS_LANG_EN, &e, title, sizeof(title), lines);
    for (int i = 0; i < n; i++)
        for (const char *p = lines[i]; *p != '\0'; p++)
            CHECK(((unsigned char)*p & 0xC0) != 0x80 || (p > lines[i] && ((unsigned char)p[-1] & 0x80) != 0));
}

static void test_remove_and_install_all_confirm(void)
{
    char title[64], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    int n = fs_ui_build_remove_confirm(FS_LANG_EN, "Anemone3DS", title, sizeof(title), lines);
    CHECK_EQ_STR(title, "Remove Anemone3DS?");
    CHECK_EQ_INT(n, 3);
    CHECK_EQ_STR(lines[0], "It leaves your list (its section of apps.ini).");
    CHECK_EQ_STR(lines[1], "The app stays installed on the SD card.");
    n = fs_ui_build_remove_confirm(FS_LANG_ES, "X", title, sizeof(title), lines);
    CHECK_EQ_STR(title, "¿Quitar X?");
    CHECK_EQ_STR(lines[1], "La app sigue instalada en la tarjeta SD.");

    const char *names[8] = {"A", "B", "C", "D", "E", "F", "G", "H"};
    n = fs_ui_build_install_all_confirm(FS_LANG_EN, names, NULL, 1, title, sizeof(title), lines, false);
    CHECK_EQ_STR(title, "Install 1 missing app?");
    CHECK_EQ_INT(n, 2);
    CHECK_EQ_STR(lines[0], "A");
    n = fs_ui_build_install_all_confirm(FS_LANG_EN, names, NULL, 5, title, sizeof(title), lines, false);
    CHECK_EQ_STR(title, "Install 5 missing apps?");
    CHECK_EQ_INT(n, 6);
    CHECK_EQ_STR(lines[4], "E");
    n = fs_ui_build_install_all_confirm(FS_LANG_ES, names, NULL, 8, title, sizeof(title), lines, false);
    CHECK_EQ_STR(title, "¿Instalar 8 apps que faltan?");
    CHECK_EQ_INT(n, 6);
    CHECK_EQ_STR(lines[3], "D");
    CHECK_EQ_STR(lines[4], "... y 4 más");
}


static void test_install_all_flags_and_result(void)
{
    char title[64], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    const char *names[3] = {"Plain", "Cia", "Both"};
    const unsigned char flags[3] = {0, FS_UI_ALL_CIA, FS_UI_ALL_CIA | FS_UI_ALL_EXTRAS};
    int n = fs_ui_build_install_all_confirm(FS_LANG_EN, names, flags, 3, title, sizeof(title), lines, false);
    CHECK_EQ_INT(n, 4);
    CHECK_EQ_STR(lines[0], "Plain");
    CHECK_EQ_STR(lines[1], "Cia (CIA, asks again)");
    CHECK_EQ_STR(lines[2], "Both (CIA, asks again) +extras");
    n = fs_ui_build_install_all_confirm(FS_LANG_ES, names, flags, 3, title, sizeof(title), lines, false);
    CHECK_EQ_STR(lines[1], "Cia (CIA, pregunta)");
    CHECK_EQ_STR(lines[2], "Both (CIA, pregunta) +extras");
    const unsigned char only_extras[1] = {FS_UI_ALL_EXTRAS};
    n = fs_ui_build_install_all_confirm(FS_LANG_EN, names, only_extras, 1, title, sizeof(title), lines, false);
    CHECK_EQ_STR(lines[0], "Plain +extras");

    char msg[300];
    const char *failed[3] = {"A", "B", "C"};
    fs_ui_build_install_all_result(FS_LANG_EN, 3, 3, NULL, 0, 0, NULL, FS_ALL_STOP_NONE, msg, sizeof(msg), false);
    CHECK_EQ_STR(msg, "3 of 3 installed.");
    fs_ui_build_install_all_result(FS_LANG_EN, 1, 4, failed, 2, 1, NULL, FS_ALL_STOP_NONE, msg, sizeof(msg), false);
    CHECK_EQ_STR(msg, "1 of 4 installed; failed: A, B; 1 skipped.");
    fs_ui_build_install_all_result(FS_LANG_ES, 1, 4, failed, 2, 0, NULL, FS_ALL_STOP_NONE, msg, sizeof(msg), false);
    CHECK_EQ_STR(msg, "1 de 4 instaladas; fallaron: A, B.");
    fs_ui_build_install_all_result(FS_LANG_EN, 2, 5, NULL, 0, 0, "Pie3DS", FS_ALL_STOP_NETWORK, msg, sizeof(msg), false);
    CHECK_EQ_STR(msg, "2 of 5 installed; stopped at Pie3DS: network error.");
    fs_ui_build_install_all_result(FS_LANG_ES, 2, 5, NULL, 0, 0, "Pie3DS", FS_ALL_STOP_RATE, msg, sizeof(msg), false);
    CHECK_EQ_STR(msg, "2 de 5 instaladas; parada en Pie3DS: el sitio limita las consultas.");
    CHECK(strstr((fs_ui_build_install_all_result(FS_LANG_EN, 0, 1, NULL, 0, 0, "X", FS_ALL_STOP_RATE, msg, sizeof(msg), false), msg), "limiting requests") != NULL);
    CHECK(strstr((fs_ui_build_install_all_result(FS_LANG_EN, 0, 1, NULL, 0, 0, "X", FS_ALL_STOP_SD, msg, sizeof(msg), false), msg), "SD card") != NULL);
    CHECK(strstr((fs_ui_build_install_all_result(FS_LANG_EN, 0, 1, NULL, 0, 0, "X", FS_ALL_STOP_MEMORY, msg, sizeof(msg), false), msg), "memory") != NULL);
    CHECK(strstr((fs_ui_build_install_all_result(FS_LANG_EN, 0, 1, NULL, 0, 0, "X", FS_ALL_STOP_BATTERY, msg, sizeof(msg), false), msg), "battery") != NULL);
    CHECK(strstr((fs_ui_build_install_all_result(FS_LANG_EN, 0, 1, NULL, 0, 0, "X", FS_ALL_STOP_CANCELLED, msg, sizeof(msg), false), msg), "cancelled") != NULL);
    /* a stop and failures: both are said */
    fs_ui_build_install_all_result(FS_LANG_EN, 1, 5, failed, 1, 0, "Z", FS_ALL_STOP_NETWORK, msg, sizeof(msg), false);
    CHECK_EQ_STR(msg, "1 of 5 installed; failed: A; stopped at Z: network error.");
    /* a small buffer is cut, never overrun, and stays NUL-terminated */
    char tiny[24];
    fs_ui_build_install_all_result(FS_LANG_EN, 1, 5, failed, 3, 0, NULL, FS_ALL_STOP_NONE, tiny, sizeof(tiny), false);
    CHECK_EQ_INT((int)strlen(tiny), 23); /* cut exactly at the buffer */
}

static void test_update_all_texts(void)
{
    char title[64], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX], msg[300];
    const char *names[8] = {"A", "B", "C", "D", "E", "F", "G", "H"};
    const unsigned char flags[1] = {FS_UI_ALL_CIA};
    int n = fs_ui_build_install_all_confirm(FS_LANG_EN, names, flags, 1, title, sizeof(title), lines, true);
    CHECK_EQ_STR(title, "Update 1 app?");
    CHECK_EQ_INT(n, 2);
    CHECK_EQ_STR(lines[0], "A (CIA, asks again)");
    n = fs_ui_build_install_all_confirm(FS_LANG_EN, names, NULL, 5, title, sizeof(title), lines, true);
    CHECK_EQ_STR(title, "Update 5 apps?");
    CHECK_EQ_INT(n, 6);
    fs_ui_build_install_all_confirm(FS_LANG_ES, names, NULL, 1, title, sizeof(title), lines, true);
    CHECK_EQ_STR(title, "¿Actualizar 1 app?");
    fs_ui_build_install_all_confirm(FS_LANG_ES, names, NULL, 8, title, sizeof(title), lines, true);
    CHECK_EQ_STR(title, "¿Actualizar 8 apps?");
    CHECK_EQ_STR(lines[4], "... y 4 más");
    fs_ui_build_install_all_result(FS_LANG_EN, 2, 3, names, 1, 0, NULL, FS_ALL_STOP_NONE, msg, sizeof(msg), true);
    CHECK_EQ_STR(msg, "2 of 3 updated; failed: A.");
    fs_ui_build_install_all_result(FS_LANG_ES, 2, 3, NULL, 0, 0, NULL, FS_ALL_STOP_NONE, msg, sizeof(msg), true);
    CHECK_EQ_STR(msg, "2 de 3 actualizadas.");
    char name[40];
    fs_ui_update_name("ftpd", "v3.1", "v3.2.1", name, sizeof(name));
    CHECK_EQ_STR(name, "ftpd: v3.1 -> v3.2.1");
    fs_ui_update_name("ftpd", "", "v3.2.1", name, sizeof(name)); /* no tag recorded */
    CHECK_EQ_STR(name, "ftpd: v3.2.1");
    fs_ui_update_name("ftpd", "v3.2.1", "v3.2.1", name, sizeof(name)); /* the .3dsx is current, the .cia is not */
    CHECK_EQ_STR(name, "ftpd: v3.2.1");
    char small[10];
    fs_ui_update_name("ftpd", "v3.1", "v3.2.1", small, sizeof(small));
    CHECK_EQ_STR(small, "ftpd: v3.");
}

static void test_self_pill_and_chip(void)
{
    fs_ui_view v = base(FS_LANG_EN);
    fs_ui_model m = build(&v);
    CHECK_EQ_STR(m.self_pill, "");
    CHECK(!m.self_chip);
    v.self = FS_UV_SELF_AVAILABLE;
    v.self_tag = "v0.2.0";
    m = build(&v);
    CHECK_EQ_STR(m.self_pill, "FirmSync v0.2.0 available");
    CHECK_EQ_INT(m.self_status, FS_UI_UPDATE_AVAILABLE);
    CHECK(m.self_chip);
    v.lang = FS_LANG_ES;
    m = build(&v);
    CHECK_EQ_STR(m.self_pill, "FirmSync v0.2.0 disponible");
    v.lang = FS_LANG_EN;
    /* the chip belongs to the Firmware page and to an idle app */
    v.page = 1;
    m = build(&v);
    CHECK(!m.self_chip);
    CHECK_EQ_STR(m.self_pill, "FirmSync v0.2.0 available");
    v.page = 0;
    v.busy = true;
    m = build(&v);
    CHECK(!m.self_chip);
    v.busy = false;
    /* dev build: only shows the latest, no chip */
    v.self = FS_UV_SELF_DEV;
    m = build(&v);
    CHECK_EQ_STR(m.self_pill, "Dev build · latest v0.2.0");
    CHECK(!m.self_chip);
    CHECK_EQ_INT(m.self_status, FS_UI_UNKNOWN);
    v.self = FS_UV_SELF_DEV_NONE;
    m = build(&v);
    CHECK_EQ_STR(m.self_pill, "Dev build · no release yet");
    CHECK(!m.self_chip);
    v.lang = FS_LANG_ES;
    v.self = FS_UV_SELF_DEV;
    m = build(&v);
    CHECK_EQ_STR(m.self_pill, "Compilación de desarrollo · última v0.2.0");
    v.self = FS_UV_SELF_DEV_NONE;
    m = build(&v);
    CHECK_EQ_STR(m.self_pill, "Compilación de desarrollo · sin versión publicada");
    v.lang = FS_LANG_EN;
    v.self = FS_UV_SELF_REFUSED;
    m = build(&v);
    CHECK_EQ_STR(m.self_pill, "FirmSync update refused");
    CHECK_EQ_INT(m.self_status, FS_UI_ERROR);
    CHECK(!m.self_chip);
    v.lang = FS_LANG_ES;
    m = build(&v);
    CHECK_EQ_STR(m.self_pill, "Actualización de FirmSync rechazada");
    /* refused with a reason: the reason is in the pill, red */
    v.lang = FS_LANG_EN;
    v.self = FS_UV_SELF_REFUSED;
    v.self_reason = "no SHA-256";
    m = build(&v);
    CHECK_EQ_STR(m.self_pill, "Update refused: no SHA-256");
    CHECK_EQ_INT(m.self_status, FS_UI_ERROR);
    v.lang = FS_LANG_ES;
    m = build(&v);
    CHECK_EQ_STR(m.self_pill, "Actualización rechazada: no SHA-256");
    v.self_reason = "";
    m = build(&v);
    CHECK_EQ_STR(m.self_pill, "Actualización de FirmSync rechazada");
    /* the release is there but its file is not attached yet: neutral, not red, no chip */
    v.lang = FS_LANG_EN;
    v.self = FS_UV_SELF_PUBLISHING;
    v.self_tag = "v0.2.0";
    m = build(&v);
    CHECK_EQ_STR(m.self_pill, "FirmSync v0.2.0 is being published");
    CHECK_EQ_INT(m.self_status, FS_UI_UNKNOWN);
    CHECK(!m.self_chip);
    v.lang = FS_LANG_ES;
    m = build(&v);
    CHECK_EQ_STR(m.self_pill, "FirmSync v0.2.0 se está publicando");
    /* off: the reason is shown, neutral, no chip */
    v.lang = FS_LANG_EN;
    v.self = FS_UV_SELF_OFF;
    v.self_reason = "not a .3dsx path";
    m = build(&v);
    CHECK_EQ_STR(m.self_pill, "Self-update off: not a .3dsx path");
    CHECK_EQ_INT(m.self_status, FS_UI_UNKNOWN);
    CHECK(!m.self_chip);
    v.lang = FS_LANG_ES;
    m = build(&v);
    CHECK_EQ_STR(m.self_pill, "Sin autoactualización: not a .3dsx path");
    v.self_reason = "a reason that is far too long to fit in the little pill at the bottom of the top screen";
    m = build(&v);
    CHECK(strlen(m.self_pill) < sizeof(m.self_pill) && strlen(m.self_pill) > 30);
    v.self_reason = NULL;
    m = build(&v);
    CHECK_EQ_STR(m.self_pill, "Sin autoactualización");
    v.lang = FS_LANG_EN;
    m = build(&v);
    CHECK_EQ_STR(m.self_pill, "Self-update off");
    v.self_reason = NULL;
    /* a long or missing tag never overruns the pill */
    v.self = FS_UV_SELF_AVAILABLE;
    v.self_tag = "v1234567890.1234567890.1234567890-with-a-very-long-suffix-that-does-not-fit";
    m = build(&v);
    CHECK(strlen(m.self_pill) < sizeof(m.self_pill));
    v.self_tag = NULL;
    m = build(&v);
    CHECK(strlen(m.self_pill) > 0);
}

static void test_self_confirm(void)
{
    uint8_t sha[FS_SHA256_SIZE];
    for (int i = 0; i < FS_SHA256_SIZE; i++)
        sha[i] = (uint8_t)(0x10 + i);
    char title[64], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    int n = fs_ui_build_self_confirm(FS_LANG_EN, "0.1.0", "v0.2.0", "FirmSync.3dsx", 345 * 1024, sha, "sdmc:/3ds/FirmSync.3dsx", false, title,
                                     sizeof(title), lines);
    CHECK_EQ_STR(title, "Update FirmSync?");
    CHECK_EQ_INT(n, 4);
    CHECK_EQ_STR(lines[0], "v0.1.0 -> v0.2.0");
    CHECK_EQ_STR(lines[1], "File: FirmSync.3dsx, 345 KiB");
    CHECK_EQ_STR(lines[2], "Replaces: sdmc:/3ds/FirmSync.3dsx (.bak kept)");
    CHECK_EQ_STR(lines[3], "SHA-256 from GitHub: 10111213…2c2d2e2f");
    n = fs_ui_build_self_confirm(FS_LANG_EN, "0.1.0", "v0.2.0", "FirmSync.cia", 3u * 1024 * 1024, sha, NULL, true, title, sizeof(title), lines);
    CHECK_EQ_INT(n, 5);
    CHECK_EQ_STR(lines[1], "File: FirmSync.cia, 3.0 MiB");
    CHECK_EQ_STR(lines[2], "Installs: HOME Menu (CIA), over the current one");
    CHECK_EQ_STR(lines[4], "Dry run: checked, nothing is written");
    n = fs_ui_build_self_confirm(FS_LANG_ES, "0.1.0", "v0.2.0", "FirmSync.3dsx", 1024, sha, "sdmc:/3ds/F.3dsx", false, title, sizeof(title), lines);
    CHECK_EQ_STR(title, "¿Actualizar FirmSync?");
    CHECK_EQ_STR(lines[2], "Reemplaza: sdmc:/3ds/F.3dsx (se guarda .bak)");
    CHECK_EQ_STR(lines[3], "SHA-256 de GitHub: 10111213…2c2d2e2f");
    /* a running version that is a development build is shown as is; an odd tag does not overrun */
    n = fs_ui_build_self_confirm(FS_LANG_EN, "0.0.0-dev", "v0.2.0", "FirmSync.3dsx", 1, sha, "p", false, title, sizeof(title), lines);
    CHECK_EQ_STR(lines[0], "v0.0.0-dev -> v0.2.0");
    n = fs_ui_build_self_confirm(FS_LANG_EN, "0.1.0", "v0.2.0", "FirmSync.3dsx", 1, sha, "sdmc:/3ds/\n\nvery-long-path-that-goes-on-and-on-and-on-and-on-and-on-and-on-and-on-and-on-and-on-and-on/FirmSync.3dsx", false, title, sizeof(title), lines);
    CHECK(n >= 4);
    CHECK(strchr(lines[2], '\n') == NULL);
}

static void test_zip_confirm_kept(void)
{
    char title[48], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    uint8_t sha[32] = {0};
    fs_ui_zip_confirm c = {0};
    c.name = "App";
    c.tag = "v1";
    c.site = "GitHub";
    c.integrity = FS_UI_INTEGRITY_SHA256;
    c.sha256 = sha;
    int base = fs_ui_build_zip_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    c.kept = "3ds/App/config.ini, luma/plugins/";
    int n = fs_ui_build_zip_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_INT(n, base + 1);
    CHECK_EQ_STR(lines[n - 1], "Settings kept: 3ds/App/config.ini, luma/plugins/");
    n = fs_ui_build_zip_confirm(FS_LANG_ES, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(lines[n - 1], "Ajustes guardados: 3ds/App/config.ini, luma/plugins/");
    c.kept = "";
    CHECK_EQ_INT(fs_ui_build_zip_confirm(FS_LANG_EN, &c, title, sizeof(title), lines), base);
    /* all seven lines used: the kept line takes the place of the note, never overflows */
    c.kept = "a/b";
    c.has_cia = true;
    c.nwrite = 1;
    c.nconflict = 1;
    c.first_dest = "sdmc:/x";
    c.conflict_names[0] = "n";
    c.nconflict_names = 1;
    c.note = "a hint";
    n = fs_ui_build_zip_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_INT(n, FS_UI_CONFIRM_MAX_LINES);
    CHECK_EQ_STR(lines[n - 1], "Settings kept: a/b");
}

int main(void)
{
    test_pills_english();
    test_pills_spanish();
    test_fields();
    test_disabled_component_fields();
    test_notes();
    test_actions();
    test_ctrnand_note_and_sync_action();
    test_footer();
    test_header_and_passthrough();
    test_progress();
    test_progress_spinner_hint();
    test_truncation();
    test_control_characters_become_spaces();
    test_app_rows_english();
    test_app_rows_spanish();
    test_app_install_rules();
    test_app_selection_and_scroll();
    test_apps_notice();
    test_app_truncation();
    test_install_confirm();
    test_app_confirm_cia();
    test_app_confirm_extras();
    test_zip_confirm_kept();
    test_reinstall_confirm();
    test_app_format_label();
    test_app_source_label();
    test_browser_buttons();
    test_udb_row();
    test_udb_icon();
    test_udb_entry_confirm();
    test_remove_and_install_all_confirm();
    test_install_all_flags_and_result();
    test_update_all_texts();
    test_self_pill_and_chip();
    test_self_confirm();
    return CHECK_DONE();
}
