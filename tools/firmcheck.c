/* firmcheck: runs FirmSync's content checks on files from the PC, chosen by extension:
 * .firm (FIRM validation + embedded version), .3dsx, .pem (CA bundle).
 *   make firmcheck && build/host/firmcheck boot.firm boot.3dsx cacert.pem GodMode9.firm
 * Prints one line per file and exits 1 if any file fails. */
#include <stdio.h>
#include <stdlib.h>

#include "core/content.h"
#include "core/firm.h"
#include "core/paths.h"

static int check_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        printf("%s: cannot open\n", path);
        return 1;
    }
    uint8_t *data = malloc(FS_FIRM_MAX_SIZE + 1);
    size_t size = data ? fread(data, 1, FS_FIRM_MAX_SIZE + 1, f) : 0;
    fclose(f);
    if (data == NULL) {
        printf("%s: out of memory\n", path);
        return 1;
    }
    if (fs_path_has_suffix(path, ".3dsx") || fs_path_has_suffix(path, ".pem")) {
        bool ok;
        if (fs_path_has_suffix(path, ".3dsx")) {
            ok = fs_check_3dsx(data, size);
            printf("%s: %s\n", path, ok ? "OK (3DSX)" : "not a valid 3DSX");
        } else {
            size_t certs = fs_check_pem_bundle(data, size);
            ok = certs > 0;
            printf("%s: %s (%zu certificates)\n", path, ok ? "OK" : "not a valid PEM bundle", certs);
        }
        free(data);
        return ok ? 0 : 1;
    }
    int section = -1;
    fs_firm_result r = fs_firm_validate(data, size, &section);
    fs_version_t v;
    char ver[32] = "";
    if (fs_find_version_after(data, size, "Luma3DS v", &v) ||
        fs_find_version_after(data, size, "GodMode9 v", &v)) {
        fs_version_format(&v, ver, sizeof(ver));
    }
    if (r == FS_FIRM_OK) {
        printf("%s: OK%s%s\n", path, ver[0] ? ", version " : "", ver);
    } else {
        printf("%s: %s (section %d)\n", path, fs_firm_result_message(r, FS_LANG_EN), section);
    }
    free(data);
    return r == FS_FIRM_OK ? 0 : 1;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s FILE...\n", argv[0]);
        return 2;
    }
    int bad = 0;
    for (int i = 1; i < argc; i++) {
        bad |= check_file(argv[i]);
    }
    return bad;
}
