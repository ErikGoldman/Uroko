"""Runs the Rattle and C++ drivers on the same seeds and reports any seed where what they print differs.

    python3 run.py RATTLE_DRIVER CPP_DRIVER [SEEDS] [STEPS]
"""
import subprocess
import sys


def printed(driver, seed, steps):
    return subprocess.run([driver, str(seed), str(steps)], capture_output=True, text=True, check=True).stdout


def first_difference(left, right):
    for number, (a, b) in enumerate(zip(left.splitlines(), right.splitlines())):
        if a != b:
            return f"line {number}:\n  rattle: {a}\n  c++:    {b}"
    return "the outputs have different numbers of lines"


def main():
    rattle, cpp = sys.argv[1], sys.argv[2]
    seeds = int(sys.argv[3]) if len(sys.argv) > 3 else 500
    steps = int(sys.argv[4]) if len(sys.argv) > 4 else 400
    differing = 0
    for seed in range(1, seeds + 1):
        ours, theirs = printed(rattle, seed, steps), printed(cpp, seed, steps)
        if ours != theirs:
            differing += 1
            if differing <= 3:
                print(f"seed {seed} differs at {first_difference(ours, theirs)}")
    print(f"{seeds - differing} of {seeds} seeds the same ({steps} steps each)")
    sys.exit(1 if differing else 0)


if __name__ == "__main__":
    main()
