#!/usr/bin/env python3
"""Copy xcmd core sources into the Arduino sketch directory.

Arduino IDE only compiles files inside the sketch folder, so this script copies
src/*.c and inc/*.h next to arduino.ino. `clean` removes only those copied
files; user files are preserved.
"""
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
SRC_DIRS = (os.path.join(ROOT, "src"), os.path.join(ROOT, "inc"))


def core_files():
    files = set()
    for directory in SRC_DIRS:
        if not os.path.isdir(directory):
            continue
        for name in os.listdir(directory):
            if os.path.isfile(os.path.join(directory, name)):
                files.add(name)
    return files


def copy_core():
    for directory in SRC_DIRS:
        for name in sorted(os.listdir(directory)):
            path = os.path.join(directory, name)
            if os.path.isfile(path):
                shutil.copy2(path, os.path.join(HERE, name))
                print("copied", name)


def clean_core():
    for name in sorted(core_files()):
        path = os.path.join(HERE, name)
        if os.path.isfile(path):
            os.remove(path)
            print("removed", name)


def main():
    if len(sys.argv) == 1:
        copy_core()
        print("done: open arduino.ino in the Arduino IDE")
    elif len(sys.argv) == 2 and sys.argv[1] == "clean":
        clean_core()
        print("done: copied core files removed")
    else:
        print("Usage: python3 init.py [clean]")
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
