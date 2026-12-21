"""Runs the Rattle and C++ drivers on the same seeds and reports any seed where what they print differs, or where
either fails.

    python3 run.py RATTLE_DRIVER CPP_DRIVER [SEEDS] [STEPS] [delta | chain]

CPP_DRIVER is cpp/driver.cpp, built against the C++ library of commit d5cca47 as its first lines say.
"""
import subprocess
import sys


def printed(driver, seed, steps, mode):
    run = subprocess.run([driver, str(seed), str(steps)] + mode, capture_output=True, text=True)
    if run.returncode != 0:
        return None, run.stderr.strip()
    return run.stdout, None


def first_difference(left, right):
    for number, (a, b) in enumerate(zip(left.splitlines(), right.splitlines())):
        if a != b:
            return f"line {number}:\n  rattle: {a}\n  c++:    {b}"
    return "the outputs have different numbers of lines"


def main():
    rattle, cpp = sys.argv[1], sys.argv[2]
    seeds = int(sys.argv[3]) if len(sys.argv) > 3 else 500
    steps = int(sys.argv[4]) if len(sys.argv) > 4 else 400
    mode = sys.argv[5:6]
    differing = 0
    for seed in range(1, seeds + 1):
        (ours, our_error), (theirs, their_error) = printed(rattle, seed, steps, mode), printed(cpp, seed, steps, mode)
        if our_error or their_error:
            problem = f"rattle failed: {our_error}; c++ failed: {their_error}"
        elif ours != theirs:
            problem = first_difference(ours, theirs)
        else:
            continue
        differing += 1
        if differing <= 3:
            print(f"seed {seed} differs: {problem}")
    print(f"{seeds - differing} of {seeds} seeds the same ({steps} steps each{', ' + mode[0] if mode else ''})")
    sys.exit(1 if differing else 0)


if __name__ == "__main__":
    main()
