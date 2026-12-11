#!/bin/bash
mkdir -p output
for n in 1000 1000000 100000000 1000000000; do
    for p in 1 2 4 8; do
        echo "=== np = $p, n = $n ==="
        mpirun -n $p ./integration_mpi $n
        echo
    done
done | tee output/run_all.log

for n in 1000 2000 4000 8000; do
    for p in 1 2 4 8; do
        echo "=== np = $p, n = $n ==="
        mpirun -n $p ./matvec_mpi $n
        echo
    done
done | tee output/matvec.log
