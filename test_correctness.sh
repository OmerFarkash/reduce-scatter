#!/bin/bash
set -e

echo "Building..."
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)

echo "Testing Correctness N=2,3,4..."
for n in 2 3 4; do
    echo "Running with N=$n"
    ./build/reduce_scatter --nodes $n --size 1024 --seed 42 --dump out_$n.txt
    python3 reference.py --nodes $n --size 1024 --seed 42 --dump ref_$n.txt
    
    if diff -q out_$n.txt ref_$n.txt > /dev/null; then
        echo "PASS: C++ output matches Python reference for N=$n."
        rm out_$n.txt ref_$n.txt
    else
        echo "FAIL: Mismatch for N=$n! See out_$n.txt and ref_$n.txt"
        exit 1
    fi
done

echo "All tests passed."
