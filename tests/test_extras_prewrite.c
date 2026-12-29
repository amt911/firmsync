/* fs_extras_prewrite: the check made again right before each write (destination rules, then "the SD is still what the
 * plan saw"). Expected values by hand. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/extras.h"

typedef struct {
    const char *path;
    const char *content; /* NULL = a folder */
} sd_file;
typedef struct {
    sd_file files[6];
    size_t n;
    const char *unreadable; /* a path the disk cannot be asked about */
} fake_sd;

static bool disk_fn(const char *path, bool want_hash, fs_extras_disk_info *info, void *ctx)
{
    const fake_sd *d = ctx;
    memset(info, 0, sizeof(*info));
    if (d->unreadable != NULL && strcmp(d->unreadable, path) == 0) {
        return false;
    }
    for (size_t i = 0; i < d->n; i++) {
        const size_t n = strlen(path);
        if (strncmp(d->files[i].path, path, n) == 0 && d->files[i].path[n] == '/') { /* a folder of a file that exists exists */
            info->exists = info->is_dir = true;
        }
        if (strcmp(d->files[i].path, path) == 0) {
            info->exists = true;
            if (d->files[i].content == NULL) {
                info->is_dir = true;
            } else if (want_hash) {
                fs_sha256((const uint8_t *)d->files[i].content, strlen(d->files[i].content), info->sha256);
            }
        }
    }
    return true;
}

static fs_config_t cfg;
static fs_state_t st;

static fs_extra_item item(fs_extra_action a, const char *dest, const char *seen_content)
{
    fs_extra_item it;
    memset(&it, 0, sizeof(it));
    it.action = a;
    snprintf(it.dest, sizeof(it.dest), "%s", dest);
    snprintf(it.target, sizeof(it.target), a == FS_EXTRA_NEW ? "%s.new" : "%s", dest);
    it.dest_exists = seen_content != NULL;
    if (seen_content != NULL) {
        fs_sha256((const uint8_t *)seen_content, strlen(seen_content), it.dest_sha);
    }
    return it;
}

int main(void)
{
    fs_config_defaults(&cfg);
    fs_state_init(&st);
    fs_extras_dest_result why = FS_EXTRAS_DEST_OK;
    fake_sd sd = {{{"sdmc:/3ds/nimbus/update/a.bin", "old"}}, 1, NULL};

    /* the SD is as the plan saw it */
    fs_extra_item it = item(FS_EXTRA_REPLACE, "sdmc:/3ds/nimbus/update/a.bin", "old");
    CHECK_EQ_INT(fs_extras_prewrite(&cfg, &st, &it, disk_fn, &sd, &why), FS_EXTRAS_PRE_OK);
    /* a new file where nothing was and nothing is */
    it = item(FS_EXTRA_WRITE, "sdmc:/3ds/nimbus/update/b.bin", NULL);
    CHECK_EQ_INT(fs_extras_prewrite(&cfg, &st, &it, disk_fn, &sd, &why), FS_EXTRAS_PRE_OK);

    /* the destination rules apply again: a plan (even a forged one) for a forbidden place is refused */
    it = item(FS_EXTRA_WRITE, "sdmc:/boot.firm", NULL);
    CHECK_EQ_INT(fs_extras_prewrite(&cfg, &st, &it, disk_fn, &sd, &why), FS_EXTRAS_PRE_FORBIDDEN);
    CHECK_EQ_INT(why, FS_EXTRAS_DEST_BOOT);
    it = item(FS_EXTRA_WRITE, "sdmc:/3ds/firmsync/state.json", NULL);
    CHECK_EQ_INT(fs_extras_prewrite(&cfg, &st, &it, disk_fn, &sd, &why), FS_EXTRAS_PRE_FORBIDDEN);
    CHECK_EQ_INT(why, FS_EXTRAS_DEST_FIRMSYNC);

    /* the file changed since the plan */
    it = item(FS_EXTRA_REPLACE, "sdmc:/3ds/nimbus/update/a.bin", "other");
    CHECK_EQ_INT(fs_extras_prewrite(&cfg, &st, &it, disk_fn, &sd, &why), FS_EXTRAS_PRE_CHANGED);
    /* it was absent and now it is there */
    it = item(FS_EXTRA_WRITE, "sdmc:/3ds/nimbus/update/a.bin", NULL);
    CHECK_EQ_INT(fs_extras_prewrite(&cfg, &st, &it, disk_fn, &sd, &why), FS_EXTRAS_PRE_CHANGED);
    /* a .new target that appeared */
    sd.files[sd.n++] = (sd_file){"sdmc:/3ds/nimbus/update/a.bin.new", "x"};
    it = item(FS_EXTRA_NEW, "sdmc:/3ds/nimbus/update/a.bin", "old");
    CHECK_EQ_INT(fs_extras_prewrite(&cfg, &st, &it, disk_fn, &sd, &why), FS_EXTRAS_PRE_CHANGED);
    sd.n--;
    CHECK_EQ_INT(fs_extras_prewrite(&cfg, &st, &it, disk_fn, &sd, &why), FS_EXTRAS_PRE_OK);

    /* a folder where a file goes, and a disk that cannot be read */
    sd.files[sd.n++] = (sd_file){"sdmc:/3ds/nimbus/update/dir", NULL};
    it = item(FS_EXTRA_WRITE, "sdmc:/3ds/nimbus/update/dir", NULL);
    CHECK_EQ_INT(fs_extras_prewrite(&cfg, &st, &it, disk_fn, &sd, &why), FS_EXTRAS_PRE_UNREADABLE);
    sd.unreadable = "sdmc:/3ds/nimbus/update/a.bin";
    it = item(FS_EXTRA_REPLACE, "sdmc:/3ds/nimbus/update/a.bin", "old");
    CHECK_EQ_INT(fs_extras_prewrite(&cfg, &st, &it, disk_fn, &sd, &why), FS_EXTRAS_PRE_UNREADABLE);
    sd.unreadable = "sdmc:/3ds/nimbus/update/a.bin.new";
    it = item(FS_EXTRA_NEW, "sdmc:/3ds/nimbus/update/a.bin", "old");
    CHECK_EQ_INT(fs_extras_prewrite(&cfg, &st, &it, disk_fn, &sd, &why), FS_EXTRAS_PRE_UNREADABLE);

    /* the .new target goes through the destination rules too (an app whose path is "<file>.new") */
    fs_config_t *c2 = malloc(sizeof(*c2));
    fs_config_defaults(c2);
    c2->napps = 1;
    c2->apps[0].format = FS_APP_FMT_3DSX;
    snprintf(c2->apps[0].path, sizeof(c2->apps[0].path), "sdmc:/3ds/Foo.3dsx.new");
    sd.unreadable = NULL;
    sd.n = 1;
    sd.files[0] = (sd_file){"sdmc:/3ds/Foo.3dsx", "old"};
    it = item(FS_EXTRA_NEW, "sdmc:/3ds/Foo.3dsx", "old");
    CHECK_EQ_INT(fs_extras_prewrite(c2, &st, &it, disk_fn, &sd, &why), FS_EXTRAS_PRE_FORBIDDEN);
    CHECK_EQ_INT(why, FS_EXTRAS_DEST_APP_PATH);
    /* the same at plan time: the update would send the extra to that path as .new */
    static fs_extras_scan scan;
    static fs_extras_plan plan;
    memset(&scan, 0, sizeof(scan));
    scan.n = 1;
    snprintf(scan.files[0].rel, sizeof(scan.files[0].rel), "3ds/Foo.3dsx");
    scan.files[0].size = 3;
    fs_sha256((const uint8_t *)"new", 3, scan.files[0].sha256);
    CHECK_EQ_INT(fs_extras_plan_build(c2, &st, false, &scan, disk_fn, &sd, FS_LANG_EN, &plan), FS_EXTRAS_FORBIDDEN);
    /* another app's own path is refused for a file of any app, a zip app's included (zip apps have no path of their own) */
    c2->napps = 2;
    c2->apps[0].format = FS_APP_FMT_ZIP;
    c2->apps[0].path[0] = '\0';
    c2->apps[1].format = FS_APP_FMT_BOTH;
    snprintf(c2->apps[1].path, sizeof(c2->apps[1].path), "sdmc:/3ds/Other.3dsx");
    CHECK_EQ_INT(fs_extras_dest_check(c2, &st, "sdmc:/3ds/Other.3dsx"), FS_EXTRAS_DEST_APP_PATH);
    CHECK_EQ_INT(fs_extras_dest_check(c2, &st, "sdmc:/3ds/Fine.bin"), FS_EXTRAS_DEST_OK);
    free(c2);
    return CHECK_DONE();
}
