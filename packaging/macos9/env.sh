# Where things are. LOOM_OS9: everything that is not in this repository (README.md).
W=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
B=${LOOM_OS9:-$HOME/.local/share/loom-macos9}
T=$B/Retro68-build/toolchain
CXX=$T/bin/powerpc-apple-macos-g++ CC=$T/bin/powerpc-apple-macos-gcc
CACHE=$(command -v ccache || true)
# One build for the G3 and the G4: whatever uses AltiVec has files of its own.
CPU="-mcpu=750 -mminimal-toc -ffunction-sections -fdata-sections"
export W B T CXX CC CACHE CPU
