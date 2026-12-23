#!/usr/bin/env bash
set -eu
src=UOV-R3/Optimized_Implementation/gfni/Ip_pkc
gcc -std=gnu11 -march=native -O3 -I"$src" -Wall -Wextra -fopenmp "$(dirname "$0")/../../benchmarks/x86/repeat.c" obj/*.o -lcrypto -pthread -o repeat
export OMP_DYNAMIC=false OMP_PROC_BIND=close OMP_PLACES=cores
./repeat directory.bin >results/repeat.csv 2>results/repeat.check
