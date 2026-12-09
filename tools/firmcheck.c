/* firmcheck: runs FirmSync's FIRM validation on files from the PC.
 *   make firmcheck && build/host/firmcheck boot.firm GodMode9.firm
 * Prints one line per file and exits 1 if any file is not a valid FIRM. */
#include <stdio.h>
#include <stdlib.h>

#include "core/firm.h"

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
        printf("%s: %s (section %d)\n", path, fs_firm_result_message(r), section);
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
