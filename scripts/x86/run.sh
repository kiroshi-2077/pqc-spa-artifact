#!/usr/bin/env bash
# Run from a private scratch directory with the four pinned archives.
set -eu
base=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p results
export CC=gcc OPENSSL_PREFIX=/usr OMP_DYNAMIC=false
case "$1" in
uov)
echo '13a1c0e9b3c17022c79e611f27e1210471d7ee0a65b4df6cccb872e8b115c7b9  UOV-R3.zip' | sha256sum -c -
src=UOV-R3/Optimized_Implementation/gfni/Ip_pkc
unzip -qo UOV-R3.zip "$src/*"
mkdir -p obj
(cd obj && gcc -O3 -march=native -std=gnu11 -I../"$src" -c ../"$src"/*.c)
for f in "$base"/../benchmarks/uov/*.c "$base"/../benchmarks/x86/test_rows.c; do
    gcc -std=gnu11 -march=native -O3 -I"$src" -Wall -Wextra -fopenmp "$f" obj/*.o -lcrypto -pthread -o "$(basename "$f" .c)"
done
./test_rows >results/rows.txt
;;
enroll)
./enroll directory.bin 100000 >results/enroll.txt
;;
measure)
./micro >results/micro.csv 2>results/micro.check
./gateway directory.bin >results/gateway.csv 2>results/gateway.check
./gateway directory.bin cohorts >results/cohorts.csv 2>results/cohorts.check
./gateway groups >results/groups.csv 2>results/groups.check
cp "$base"/uov/{summarize,compare_rotation}.py results/
python3 -B results/summarize.py
python3 -B results/compare_rotation.py
;;
mayo|check)
echo 'aeadab9e7a9262bf43a1b763f49043cae842bb3179fd0d7c4f067b72eeb16eeb  MAYO.zip' | sha256sum -c -
d=MAYO/Additional_Implementations/AVX2
unzip -qo MAYO.zip "$d/*"
opts=(-O3)
if [[ $1 = check ]]; then opts=(-O1 -fsanitize=address,undefined -fno-sanitize-recover=all);fi
for v in 1 2;do
    python3 -B -c 'import sys
for line in sys.stdin:
    if line.startswith(("pk = ","sm = ")):sys.stdout.buffer.write(bytes.fromhex(line[5:]))' < "$d/KAT/PQCsignKAT_24_MAYO_$v.rsp" >public.bin
    gcc -std=gnu11 -march=native -funroll-loops "${opts[@]}" -I"$d/include" -I"$d"/src{,/common,/AVX2,/generic} \
      -DENABLE_AESNI -DMAYO_BUILD_TYPE_AVX2 -DMAYO_AVX -DTARGET_AMD64 -DTARGET_OS_UNIX -DMAYO_VARIANT=MAYO_$v \
      "$base"/../benchmarks/mayo/bench.c "$d"/src/{arithmetic,params}.c "$d"/src/common/{randombytes_system,aes_c,aes128ctr,aes_neon,fips202,mem}.c -o mayo_bench
    ./mayo_bench public.bin
done >results/"$1".txt
;;
rest)
python3 -B "$base"/controls/run.py Falcon-impl-20211101.zip >results/controls.csv
python3 -B "$base"/snova/run.py SNOVA_Round3.zip >results/snova.txt
;;
*) echo 'Expected uov, enroll, measure, mayo, check or rest' >&2; exit 1;;
esac
