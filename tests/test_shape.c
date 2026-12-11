#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/shape.h"

static void test_snap(void)
{
    CHECK(fs_shape_snap(3.49f) == 3.0f);
    CHECK(fs_shape_snap(3.5f) == 4.0f);
    CHECK(fs_shape_snap(-0.4f) == 0.0f);
    CHECK(fs_shape_snap(-0.5f) == 0.0f);
    CHECK(fs_shape_snap(-0.6f) == -1.0f);
    CHECK(fs_shape_snap(-2.5f) == -2.0f);
    CHECK(fs_shape_snap(7.0f) == 7.0f);
}

static void test_shape_radius(void)
{
    CHECK_EQ_INT(fs_shape_radius2(8, 384, 34), 16);
    CHECK_EQ_INT(fs_shape_radius2(8, 40, 16), 16);
    CHECK_EQ_INT(fs_shape_radius2(10, 20, 6), 6);   /* shrinks to 3 px */
    CHECK_EQ_INT(fs_shape_radius2(1.5f, 3, 2), 0);  /* thumb 2 px high: square */
    CHECK_EQ_INT(fs_shape_radius2(13, 52, 26), 26);
    CHECK_EQ_INT(fs_shape_radius2(5, 30, 30), 8);   /* 5 px wanted: 4 px baked */
    CHECK_EQ_INT(fs_shape_radius2(8, 14, 384), 14); /* the width limits, not the height */
    CHECK_EQ_INT(fs_shape_radius2(0, 50, 50), 0);   /* no radius wanted */
    CHECK_EQ_INT(fs_shape_radius2(1.5f, 3, 3), 3);  /* smallest radius, exactly fitting */
    CHECK_EQ_INT(fs_shape_radius2(99, 999, 999), 26); /* never above the largest */
}

/* The sprite names in gfx/ui.t3s ("ui/disc_r1_5.png" = 1.5 px) give exactly the table, in half pixels. */
static void test_radii_match_atlas(void)
{
    for (int i = 1; i < FS_SHAPE_NRADII; i++)
        CHECK(fs_shape_radii2[i] > fs_shape_radii2[i - 1]);

    FILE *f = fopen("gfx/ui.t3s", "r");
    CHECK(f != NULL);
    if (f == NULL)
        return;
    int found[FS_SHAPE_NRADII] = { 0 };
    int ndisc = 0;
    char line[256];
    while (fgets(line, sizeof line, f) != NULL) {
        const char *p = strstr(line, "disc_r");
        if (p == NULL)
            continue;
        p += 6;
        int r2 = 0;
        while (*p >= '0' && *p <= '9')
            r2 = r2 * 10 + (*p++ - '0');
        r2 *= 2;
        if (p[0] == '_' && p[1] == '5') {
            r2 += 1;
            p += 2;
        }
        CHECK(strncmp(p, ".png", 4) == 0);
        int hit = -1;
        for (int i = 0; i < FS_SHAPE_NRADII; i++)
            if (fs_shape_radii2[i] == r2)
                hit = i;
        CHECK(hit >= 0);
        if (hit >= 0)
            found[hit]++;
        ndisc++;
    }
    fclose(f);
    CHECK_EQ_INT(ndisc, FS_SHAPE_NRADII);
    for (int i = 0; i < FS_SHAPE_NRADII; i++)
        CHECK_EQ_INT(found[i], 1);
}

int main(void)
{
    test_snap();
    test_shape_radius();
    test_radii_match_atlas();
    return CHECK_DONE();
}
