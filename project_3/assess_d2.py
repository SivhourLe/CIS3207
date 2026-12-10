#!/usr/bin/env python3
"""
assess_d2.py  --  Deliverable 2 assessment script
Project 3: Linux Shell  |  Component 4

Tests:
  1.  make succeeds
  2.  ls > file: no terminal output
  3.  ls > file: file created with content
  4.  ls > file: file looks like directory listing
  5.  > truncates existing file
  6.  sort < file: output is correctly sorted
  7.  sort < in > out: no terminal output
  8.  sort < in > out: output file created with sorted content
  9.  sleep 5 &: shell re-prompts quickly (< 2s)
  10. sleep 5 &: PID printed
  11. Shell still alive and responsive after & job

Usage:
    python3 assess_d2.py [path/to/shell/directory]
"""
import subprocess, os, sys, re, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from shell_driver import Shell

SHELL_BINARY  = "./tush"
BUILD_COMMAND = ["make"]
BG_LIMIT      = 2.0    # shell must re-prompt within this many seconds for &

USE_COLOUR = sys.stdout.isatty()
GREEN  = "\033[32m" if USE_COLOUR else ""
RED    = "\033[31m" if USE_COLOUR else ""
YELLOW = "\033[33m" if USE_COLOUR else ""
BOLD   = "\033[1m"  if USE_COLOUR else ""
RESET  = "\033[0m"  if USE_COLOUR else ""

results = []

def record(name, passed, detail=""):
    results.append((name, passed, detail))
    sym = f"{GREEN}PASS{RESET}" if passed else f"{RED}FAIL{RESET}"
    print(f"  {sym}  {name}")
    if detail:
        for l in detail.strip().splitlines(): print(f"        {l}")

def section(title):
    print(f"\n{BOLD}{title}{RESET}")
    print("  " + "-"*(len(title)+2))

def terminal_lines(raw):
    out = []
    for l in raw.splitlines():
        l = l.strip()
        if l and not l.rstrip(" ").endswith(">") and l not in (">","tush>"):
            out.append(l)
    return out


def main():
    shell_dir = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else ".")
    print(f"\n{BOLD}{'='*60}{RESET}")
    print(f"{BOLD}  Project 3 \u2014 Deliverable 2 Assessment{RESET}")
    print(f"{BOLD}  Component 4  |  {shell_dir}{RESET}")
    print(f"{BOLD}{'='*60}{RESET}")

    section("0. Build")
    try:
        r = subprocess.run(BUILD_COMMAND, cwd=shell_dir,
                           capture_output=True, text=True, timeout=30)
        ok = r.returncode == 0
        record("make succeeds", ok, "" if ok else r.stderr[:300])
        if not ok: return _finish(shell_dir)
    except subprocess.TimeoutExpired:
        record("make succeeds", False, "timed out")
        return _finish(shell_dir)

    try:
        shell = Shell(SHELL_BINARY, shell_dir)
    except Exception as e:
        record("Shell launches", False, str(e))
        return _finish(shell_dir)

    tmp_in  = "/tmp/tush_d2_in.txt"
    tmp_out = "/tmp/tush_d2_out.txt"
    tmp_both= "/tmp/tush_d2_both.txt"
    with open(tmp_in, "w") as f:
        f.write("banana\napple\ncherry\ndate\n")
    for p in (tmp_out, tmp_both):
        try: os.remove(p)
        except OSError: pass

    # ── Output redirection ─────────────────────────────────────────────
    section("1. Output Redirection  >")
    out, _ = shell.run(f"ls > {tmp_out}")
    tlines = terminal_lines(out)
    record("ls > file: no directory listing on terminal", len(tlines)==0,
           "" if not tlines else "Terminal output:\n"+"\n".join(tlines[:5]))

    fexists = os.path.isfile(tmp_out)
    record("ls > file: output file created", fexists,
           "" if fexists else f"Not found: {tmp_out}")

    if fexists:
        fc = open(tmp_out).read()
        record("ls > file: file has content", len(fc.strip())>0,
               "" if fc.strip() else "File is empty")
        looks_ls = any(n in fc for n in ["tush","Makefile","makefile",".c",".h"])
        record("ls > file: content looks like directory listing", looks_ls,
               "" if looks_ls else f"Content:\n{fc[:200]}")
        # truncation test
        out2,_ = shell.run(f"/bin/echo only_this > {tmp_out}")
        fc2 = open(tmp_out).read()
        record("> truncates existing file", "only_this" in fc2 and fc2.strip()=="only_this",
               "" if "only_this" in fc2 else f"After truncate:\n{fc2[:200]}")
    else:
        for n in ["ls > file: file has content",
                  "ls > file: content looks like directory listing",
                  "> truncates existing file"]:
            record(n, False, "Skipped \u2014 file not created")

    # ── Input redirection ──────────────────────────────────────────────
    section("2. Input Redirection  <")
    expected = ["apple","banana","cherry","date"]
    out, _ = shell.run(f"sort < {tmp_in}")
    got = [l.strip() for l in out.splitlines()
           if l.strip() and not l.strip().rstrip(" ").endswith(">")]
    record(f"sort < file: output correctly sorted",
           got == expected,
           "" if got==expected else f"Expected {expected}\nGot      {got}")

    # both redirections
    out, _ = shell.run(f"sort < {tmp_in} > {tmp_both}")
    tlines = terminal_lines(out)
    record("sort < in > out: no terminal output", len(tlines)==0,
           "" if not tlines else "Terminal:\n"+"\n".join(tlines[:5]))
    bexists = os.path.isfile(tmp_both)
    record("sort < in > out: output file created", bexists,
           "" if bexists else f"Not found: {tmp_both}")
    if bexists:
        bl = [l.strip() for l in open(tmp_both).readlines() if l.strip()]
        record("sort < in > out: file has sorted content",
               bl==expected,
               "" if bl==expected else f"Expected {expected}\nGot {bl}")
    else:
        record("sort < in > out: file has sorted content", False, "Skipped")

    # ── Background processing ──────────────────────────────────────────
    section("3. Background Processing  &")
    out, elapsed = shell.run_timed("sleep 5 &", wait=BG_LIMIT+0.5)
    fast = elapsed < BG_LIMIT
    record(f"sleep 5 &: re-prompts in < {BG_LIMIT}s  (got {elapsed:.2f}s)", fast,
           "" if fast else "Shell waited for sleep to finish \u2014 likely called waitpid() on background job")

    pid_found = bool(re.search(r'\b\d{2,7}\b', out))
    record("sleep 5 &: PID printed", pid_found,
           "" if pid_found else f"No PID in output: {repr(out[:200])}")

    alive = shell.is_alive()
    record("Shell alive after background job", alive)
    if alive:
        out2, _ = shell.run("echo still_alive")
        record("Shell responds to commands after &", "still_alive" in out2,
               "" if "still_alive" in out2 else f"Got: {repr(out2[:200])}")

    shell.close()
    for p in (tmp_in, tmp_out, tmp_both):
        try: os.remove(p)
        except OSError: pass
    _finish(shell_dir)


def _finish(shell_dir):
    total  = len(results)
    passed = sum(1 for _,p,_ in results if p)
    print(f"\n{BOLD}{'='*60}{RESET}")
    print(f"{BOLD}  SUMMARY  \u2014  {passed}/{total} tests passed{RESET}")
    print(f"{BOLD}{'='*60}{RESET}")
    if passed < total:
        print(f"\n  {YELLOW}Failed:{RESET}")
        for n,p,_ in results:
            if not p: print(f"    {RED}\u2022{RESET}  {n}")
    else:
        print(f"\n  {GREEN}All tests passed.{RESET}")
    print()
    path = os.path.join(shell_dir, "assess_d2_results.txt")
    with open(path,"w") as f:
        f.write("Project 3 \u2014 Deliverable 2 Assessment\n"+"="*60+"\n\n")
        for n,p,d in results:
            f.write(f"[{'PASS' if p else 'FAIL'}]  {n}\n")
            if d:
                for l in d.strip().splitlines(): f.write(f"       {l}\n")
        f.write(f"\nTotal: {passed}/{total} passed\n")
    print(f"  Results saved: {path}\n")

if __name__ == "__main__":
    main()
