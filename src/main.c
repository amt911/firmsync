// FirmSync — milestone 1: environment check ("hello world").
// Prints the version on the top screen and waits for START.
// ASCII only for now: whether the libctru console font can show Spanish accents is a
// docs/RESEARCH.md question.
#include <3ds.h>
#include <stdio.h>

#ifndef FIRMSYNC_VERSION
#error "FIRMSYNC_VERSION must be defined by the Makefile"
#endif

int main(void)
{
    gfxInitDefault();

    PrintConsole top;
    PrintConsole bottom;
    consoleInit(GFX_TOP, &top);
    consoleInit(GFX_BOTTOM, &bottom);

    consoleSelect(&top);
    printf("FirmSync v%s\n", FIRMSYNC_VERSION);
    printf("---------------------------------------------\n");
    printf("Hola, mundo.\n\n");
    printf("Esta version solo comprueba el entorno:\n");
    printf("todavia no lee ni escribe nada en la consola.\n");

    consoleSelect(&bottom);
    printf("Pulsa START para salir.\n");

    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) {
            break;
        }
        gspWaitForVBlank();
    }

    gfxExit();
    return 0;
}
