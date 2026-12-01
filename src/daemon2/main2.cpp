// loomd2: the Qt-free loomd as far as phase 2a goes. It serves IPC v1, MPRIS and the RAAT endpoint
// with an empty state: there is no Roon source yet (phase 2b ports LiveSource and plugs it in
// through runDaemon's factory). Not installed.
#include "daemon2/Daemon2.h"

#ifndef LOOM_VERSION
#define LOOM_VERSION "0.0.0"
#endif

int main(int argc, char **argv)
{
    return loom::daemon2::runDaemon(argc, argv, LOOM_VERSION, {});
}
