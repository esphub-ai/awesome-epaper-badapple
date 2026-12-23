#!/usr/bin/env bash
set -euo pipefail
mkdir -p build
cc -std=c11 -Wall -Wextra -Werror -O2 tests/refresh.c -lz -o build/refresh
build/refresh projects/epaper-badapple/movie.pmv build/decoded.raw
echo '163f8eb27aa91723be4b4d9ff5c4d83464720c45c3b1b7ecc3776a118ecfa303  build/decoded.raw' | sha256sum -c -
python3 -m unittest discover -s tests -p 'test_*.py'
cc -std=c11 -Wall -Wextra -Werror -O2 -DPAPER_DIY=1 tests/paperdiy.c -o build/paperdiy
build/paperdiy
