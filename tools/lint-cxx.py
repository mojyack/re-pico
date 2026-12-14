#!/usr/bin/env python3
# checks the c++ coding rules (AGENTS.d/common/cxx.md) that tools can see:
# - variables declared with auto (clang-query)
# - trailing return types (clang-query)
# - clang-format, which also inserts the trailing comma of enums (.clang-format)
# usage: tools/lint-cxx.py [--all | files...]   (default: files changed from HEAD)
# a line with "lint: allow" is not reported
import argparse
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

root = Path(__file__).resolve().parent.parent

matchers = {
    "variable without auto": """varDecl(isExpansionInMainFile(), unless(parmVarDecl()), unless(isImplicit()),
        unless(hasTypeLoc(loc(autoType()))),
        unless(hasTypeLoc(referenceTypeLoc(hasReferentLoc(loc(autoType()))))),
        unless(hasTypeLoc(pointerTypeLoc(hasPointeeLoc(loc(autoType()))))),
        isDefinition(),
        unless(hasParent(declStmt(hasParent(cxxForRangeStmt())))),
        unless(isInstantiated()))""",
    "no trailing return type": """functionDecl(isExpansionInMainFile(), unless(isImplicit()), unless(hasTrailingReturn()),
        unless(cxxConstructorDecl()), unless(cxxDestructorDecl()), unless(cxxConversionDecl()),
        unless(isInstantiated()), unless(hasParent(cxxRecordDecl(isLambda()))))""",
}

# headers that need another header first
prerequisites = {
    "src/hal/led-impl.hpp": "src/soc/rp2040/hal/gpio.hpp",
}


def generated_headers() -> str:
    # the generated headers that a build puts in build/<config>/, from the generators' templates
    out = Path(tempfile.mkdtemp(prefix="lint-cxx-"))
    src = (root / "tools/halow/generate-regdb.py").read_text()
    m = re.search(r'f\.write\("{3}(// generated.*?)"{3}\)', src, re.S)
    (out / "halow-regdb.hpp").write_text(m[1])
    return str(out)


def flags_for(path: str, generated: str) -> list[str]:
    base = ["-xc++", "-std=c++23", "-Wno-everything"]
    m = re.match(r"subprojects/([^/]+)/", path)
    if m and not m[1].startswith("hw-"):
        # built for the host with meson
        return base + ["-DNOXX_TEST", "-DCOOP_FREESTANDING", f"-Isubprojects/{m[1]}/src"]
    if path.startswith("tests/"):
        return base + ["-DNOXX_TEST", "-DCOOP_FREESTANDING", "-Isrc"]
    if re.match(r"src/soc/stm32u5/|src/halow/|src/cmd/halow|subprojects/hw-stm32u585/", path):
        config, cpu = "ekh05", "cortex-m33"
    elif re.match(r"src/soc/ac636n/|src/ble/|apps/ac636n-|apps/keyboard/", path):
        config, cpu = "free3", "cortex-m0"
    else:
        config, cpu = "pico", "cortex-m0"
    flags = base + ["--target=arm-none-eabi", f"-mcpu={cpu}", "-nostdinc", "-Isrc", f"-Ibuild/{config}",
                    f"-I{generated}", "-include", f"configs/{config}/config.h", "-include",
                    "src/config-defaults.h", "-DCOOP_FREESTANDING"]
    if path in prerequisites:
        flags += ["-include", prerequisites[path]]
    return flags


def owned(path: str) -> bool:
    # tools/: host tools with external code, _*: templates and trash
    p = Path(path)
    return (p.suffix in (".cpp", ".hpp") and p.parts[0] != "tools" and "submodules" not in p.parts
            and not any(part.startswith("_") for part in p.parts) and (root / p).is_file()
            and not (root / p).is_symlink())


def all_files() -> list[str]:
    out = subprocess.run(["git", "ls-files", "*.cpp", "*.hpp"], cwd=root, capture_output=True, text=True, check=True)
    return [f for f in out.stdout.split() if owned(f)]


def changed_files() -> list[str]:
    out = subprocess.run(["git", "diff", "--name-only", "HEAD"], cwd=root, capture_output=True, text=True, check=True)
    files = set(out.stdout.split())
    out = subprocess.run(["git", "ls-files", "--others", "--exclude-standard"], cwd=root, capture_output=True,
                         text=True, check=True)
    files |= set(out.stdout.split())
    return sorted(f for f in files if owned(f))


def allowed(path: str, line: int, column: int) -> bool:
    lines = (root / path).read_text().splitlines()
    if not 0 < line <= len(lines):
        return False
    # the variable of the defer macro
    return "lint: allow" in lines[line - 1] or lines[line - 1][column - 1:].startswith("defer ")


def check(path: str, generated: str) -> list[str]:
    problems = []
    query = "set output diag\n" + "".join(f"match {re.sub(r'\s+', ' ', m)}\n" for m in matchers.values())
    out = subprocess.run(["clang-query", "-f", "/dev/stdin", path, "--", *flags_for(path, generated)], cwd=root,
                         input=query, capture_output=True, text=True)
    if re.search(r"^\d+:\d+: (Error|Matcher not found)", out.stdout + out.stderr, re.M):
        sys.exit(f"bad matcher:\n{out.stdout}{out.stderr}")
    names = list(matchers)
    # the matches of a query come before its "N matches." line
    index = 0
    seen = set()
    for line in out.stdout.splitlines():
        m = re.match(r"(\S+):(\d+):(\d+): note: \"root\" binds here", line)
        if m:
            key = (index, m[1], m[2], m[3])
            if m[1].endswith(path) and key not in seen and not allowed(path, int(m[2]), int(m[3])):
                seen.add(key)
                problems.append(f"{path}:{m[2]}:{m[3]}: {names[index]}")
        elif re.match(r"\d+ match(es)?\.", line):
            index += 1
    errors = [l for l in out.stderr.splitlines() if re.search(r": (fatal )?error:", l)]
    if errors:
        problems.append(f"{path}: {len(errors)} parse errors, results may be incomplete ({errors[0]})")
    fmt = subprocess.run(["clang-format", "--dry-run", path], cwd=root, capture_output=True, text=True)
    if "warning:" in fmt.stderr:
        problems.append(f"{path}: not clang-formatted")
    return problems


def main() -> int:
    parser = argparse.ArgumentParser(description="check the c++ coding rules")
    parser.add_argument("--all", action="store_true", help="check all user-owned sources")
    parser.add_argument("files", nargs="*")
    args = parser.parse_args()
    files = args.files or (all_files() if args.all else changed_files())
    generated = generated_headers()
    with ThreadPoolExecutor() as pool:
        results = list(pool.map(lambda f: check(f, generated), files))
    subprocess.run(["rm", "-r", generated])
    problems = [p for r in results for p in r]
    for p in problems:
        print(p)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
