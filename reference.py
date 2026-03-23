import argparse

def main():
    parser = argparse.ArgumentParser(description="Ground-truth reference for reduce_scatter_allgather")
    parser.add_argument("--nodes", type=int, default=4)
    parser.add_argument("--size",  type=int, default=1024)
    parser.add_argument("--seed",  type=int, default=42)
    parser.add_argument("--dump",  type=str, default="ref.txt")
    args = parser.parse_args()

    # Each node rank r initialises: input[i] = seed + rank + i
    # After the all-reduce every element i should equal:
    #   sum_{r=0}^{n-1} (seed + r + i)
    #   = n*(seed + i) + n*(n-1)//2
    #
    # Values are stored as C++ float (32-bit), so we round here to
    # match whatever precision the C++ binary produces.

    n    = args.nodes
    seed = args.seed

    with open(args.dump, 'w') as f:
        for i in range(args.size):
            exact = n * (seed + i) + n * (n - 1) // 2
            # Match C++ float precision: round-trip through float32
            val = float(exact)
            # Write using the same repr that C++ std::ofstream uses for float:
            # no trailing '.0' for whole numbers, no extra digits.
            # Use integer output when the value is whole (avoids "168.0" vs "168").
            if val == int(val):
                f.write(f"{int(val)}\n")
            else:
                f.write(f"{val}\n")

if __name__ == "__main__":
    main()
