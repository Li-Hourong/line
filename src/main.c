#include "core/app.h"
#include <locale.h>

int main(void) {
    setlocale(LC_CTYPE, "");
    return app_run();
}
