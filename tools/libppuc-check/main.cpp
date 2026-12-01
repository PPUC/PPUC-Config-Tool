// libppuc-check: loads an io-boards.yaml with libppuc's own PPUC::LoadConfiguration(), the code
// ppuc-pinmame loads it with, and says whether libppuc accepts it. Nothing is opened: no serial
// port, no board. libppuc's warnings (an unprotected coil, say) go to stdout as libppuc prints
// them; a refusal goes to stderr and the exit status is 1.

#include <cstdio>
#include <exception>

#include "PPUC.h"

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::fprintf(stderr, "usage: libppuc-check <io-boards.yaml>\n");
        return 2;
    }
    try {
        PPUC ppuc;
        ppuc.LoadConfiguration(argv[1]);
    } catch (const std::exception& exception) {
        std::fprintf(stderr, "libppuc refuses %s: %s\n", argv[1], exception.what());
        return 1;
    }
    std::printf("libppuc accepts %s\n", argv[1]);
    return 0;
}
