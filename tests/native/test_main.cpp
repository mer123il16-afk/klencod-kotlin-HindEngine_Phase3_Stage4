#include "test_common.h"
void runLogicTests();
void runScriptTests();
#ifdef WITH_GL
void runGlTests();
#endif
int main() {
    runLogicTests();
    runScriptTests();
#ifdef WITH_GL
    runGlTests();
#endif
    std::printf("\n%d checks passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
