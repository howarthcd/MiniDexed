// Circle refuses to chain-boot in a multi-core build, because secondary cores may be running the old kernel. The
// libraries are built for multi-core (for MiniDexed), but the stub never starts cores 1 to 3: they still wait in the
// firmware's spin loop, as after power-on, and the new kernel starts them. So Circle's chain boot is compiled here
// again without that check; this object replaces the library's.
#undef ARM_ALLOW_MULTI_CORE
#include "../../circle-stdlib/libs/circle/lib/chainboot.cpp"
