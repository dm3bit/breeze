#include "breeze.h"
#include "ubench.h"

static const char* volatile version_sink;

UBENCH(breeze, version)
{
    version_sink = breeze_version();
}

UBENCH_MAIN();