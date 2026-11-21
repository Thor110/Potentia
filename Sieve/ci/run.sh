#!/usr/bin/env bash
# Runs Sieve's CI steps (ci/steps/*.sh) here, any of them or all, each as GitHub runs it
# (ci/README.md):
#
#   ci/run.sh                      every step (those marked "only: Linux" only on Linux)
#   ci/run.sh 10 web               steps by number, or by a word of their file's name
#   ci/run.sh --list               the steps, and what each checks
#   ci/run.sh --changed            only the steps the files changed since the last commit reach
#   ci/run.sh --changed-since REF  only the steps the files changed since REF reach (ci/reach.txt
#                                  says which; the help check is run as well); with --dry, only
#                                  what they reach is shown
#   ci/run.sh --build DIR 03       the build to use (default: build/, else out/build/x64-Release,
#                                  else out/build/linux-release)
#   ci/run.sh --keep 10            keep the folder it ran in (it is kept anyway when a step fails)
#   ci/run.sh --clean              remove the folders earlier runs left in the temporary folder
#                                  (sieve-ci-*: failed or stopped runs, or ones Windows held on to)
#
# The steps write files where they run, so they run in a fresh copy of the Sieve folder (made
# once for all the steps asked for), with the build copied in as build/. Each step's output goes to
# a log; a failed step's last lines are shown, with where its log is. Each step's commands go to
# a .trace beside its log as they start, so the last line of one says where a step is.
set -o pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
build="" keep=0 list=0 clean=0 asked=() changed="" dry=0
while [ $# -gt 0 ]; do
    case "$1" in
        --build) build="$2"; shift 2 ;;
        --keep) keep=1; shift ;;
        --clean) clean=1; shift ;;
        --list) list=1; shift ;;
        --changed) changed=HEAD; shift ;;
        --dry) dry=1; shift ;;
        --changed-since) changed="$2"; shift 2 ;;
        -h|--help) sed -n '2,22p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) asked+=("$1"); shift ;;
    esac
done
# A folder removed, whatever held it (Edward, 2 November 2026: on Windows the folder was never
# removed, and earlier runs' had left more than 2 GB): everything made writable first, five tries a
# couple of seconds apart (a program or a virus scanner may hold a file a moment after it closes),
# then Windows' own rmdir where there is one; said plainly where it still cannot be.
remove_folder() {
    local d="$1" n
    for n in 1 2 3 4 5; do
        [ -e "$d" ] || return 0
        chmod -R u+w "$d" 2> /dev/null
        rm -rf "$d" 2> /dev/null
        [ -e "$d" ] || return 0
        if command -v cygpath > /dev/null 2>&1 && command -v cmd > /dev/null 2>&1; then
            # (Git Bash's turning of /x into paths off, so /c /s /q reach cmd as they are written; and
            # no input, so cmd can never sit waiting at a prompt: with //c, which the turning off left
            # as it was, cmd opened one and the run never ended, 2 November 2026.)
            MSYS2_ARG_CONV_EXCL="*" cmd /c rmdir /s /q "$(cygpath -w "$d")" < /dev/null > /dev/null 2>&1
            [ -e "$d" ] || return 0
        fi
        sleep 2
    done
    echo "could not remove $d ($(du -sh "$d" 2> /dev/null | cut -f1) left): something still holds a file in it; ci/run.sh --clean removes it later"
    return 1
}
tmp_root="${TMPDIR:-/tmp}"
if [ "$clean" = 1 ]; then
    left=0
    for d in "$tmp_root"/sieve-ci-*; do
        [ -d "$d" ] || continue
        size="$(du -sh "$d" 2> /dev/null | cut -f1)"
        if remove_folder "$d"; then echo "removed   $d ($size)"; else left=1; fi
    done
    [ "$left" = 0 ] && echo "no earlier CI folders left in $tmp_root"
    exit "$left"
fi
# Earlier runs' folders still here (kept for a failure, a stop, or a file held): said once.
old_runs=("$tmp_root"/sieve-ci-*)
if [ -d "${old_runs[0]}" ]; then
    echo "note      ${#old_runs[@]} earlier CI folder(s) in $tmp_root ($(du -sch "${old_runs[@]}" 2> /dev/null | tail -n 1 | cut -f1) in all): ci/run.sh --clean removes them"
fi
steps=("$here"/ci/steps/*.sh)
if [ "$list" = 1 ]; then
    for s in "${steps[@]}"; do
        printf '%-22s %s%s\n' "$(basename "$s" .sh)" "$(sed -n '2s/^# Sieve CI, step [0-9]*: //p' "$s")" "$(grep -q '^# only: Linux' "$s" && echo '  (Linux only)')"
    done
    exit 0
fi
# Only what a change reaches (IDEAS 19.202): the files changed since REF (and those not yet added),
# each mapped to its steps by the first rule of ci/reach.txt it matches, or to every step where none
# does, and to any step whose script names it. Each file is shown with what it reaches and why.
if [ -n "$changed" ]; then
    command -v git > /dev/null 2>&1 || { echo "--changed needs git"; exit 2; }
    files="$(cd "$here" && { git diff --name-only --relative "$changed" -- . ; git ls-files --others --exclude-standard -- . ; } | sort -u)"
    [ -n "$files" ] || { echo "nothing changed since $changed"; exit 0; }
    reached=()
    while IFS= read -r f; do
        [ -n "$f" ] || continue
        why="" got=""
        while read -r pat stepsof; do
            case "$pat" in ''|'#'*) continue ;; esac
            # (unquoted, so the pattern's * matches across folders too)
            if [[ "$f" == $pat ]]; then why="$pat"; got="$stepsof"; break; fi
        done < "$here/ci/reach.txt"
        if [ -z "$why" ]; then why="no rule: every step"; got="all"; fi
        # A step's own script reaches that step.
        case "$f" in ci/steps/[0-9][0-9]-*.sh) got="${f:9:2}"; why="its own script" ;; esac
        [ "$got" = "all" ] && got="$(for s in "${steps[@]}"; do basename "$s" .sh | cut -c1-2; done | tr '\n' ' ')"
        [ "$got" = "none" ] && got=""
        # A file named in a step's commands (by its path within Sieve/; not in its comments) reaches
        # that step too.
        for s in "${steps[@]}"; do
            # (counted, not grep -q: with pipefail, -q stopping at the first match would fail the pipe)
            if [ "$(grep -v '^[[:space:]]*#' "$s" | grep -cF -- "$f")" -gt 0 ]; then got="$got $(basename "$s" .sh | cut -c1-2)"; fi
        done
        got="$(echo $got | tr ' ' '\n' | sort -u | tr '\n' ' ' | sed 's/ *$//')"
        printf 'reaches   %-44s %s (%s)\n' "$f" "${got:-no step}" "$why"
        for n in $got; do reached+=("$n"); done
    done <<< "$files"
    asked=($(printf '%s\n' "${reached[@]}" | sort -u))
    # Off Linux, the steps marked "only: Linux" are left out, as they are when no step is named
    # (named one by one, they still run).
    if [ "$(uname)" != Linux ]; then
        kept=()
        for n in "${asked[@]}"; do
            s=("$here"/ci/steps/"$n"-*.sh)
            if [ -f "${s[0]}" ] && grep -q '^# only: Linux' "${s[0]}"; then echo "skipped   $(basename "${s[0]}" .sh) (Linux only)"; else kept+=("$n"); fi
        done
        asked=("${kept[@]}")
    fi
    # The checks every change gets: the help, and the settings file against the code.
    py="$(command -v python3 || command -v python)"
    (cd "$here" && "$py" -I tools/check_help.py) || exit 1
    if [ ${#asked[@]} -eq 0 ]; then echo "no step reached: nothing more to run"; exit 0; fi
    echo "steps     ${asked[*]}"
    [ "$dry" = 1 ] && exit 0
fi
# Which steps: every one, or those whose number or name the words give.
chosen=()
for s in "${steps[@]}"; do
    n=$(basename "$s" .sh)
    if [ ${#asked[@]} -eq 0 ]; then
        if grep -q '^# only: Linux' "$s" && [ "$(uname)" != Linux ]; then
            echo "skipped   $n (Linux only)"
            continue
        fi
        chosen+=("$n")
        continue
    fi
    for w in "${asked[@]}"; do
        if [ "${n%%-*}" = "$w" ] || [ "${n%%-*}" = "0$w" ] || { [[ ! "$w" =~ ^[0-9]+$ ]] && [[ "$n" == *"$w"* ]]; }; then chosen+=("$n"); break; fi
    done
done
[ ${#chosen[@]} -gt 0 ] || { echo "no step matches: ${asked[*]} (ci/run.sh --list)"; exit 2; }
# The build: given, or found.
if [ -z "$build" ]; then
    for b in "$here/build" "$here/out/build/x64-Release" "$here/out/build/linux-release"; do
        if [ -e "$b/sieve" ] || [ -e "$b/sieve.exe" ]; then build="$b"; break; fi
    done
fi
[ -n "$build" ] && { [ -e "$build/sieve" ] || [ -e "$build/sieve.exe" ]; } || { echo "no build with sieve in it: build Release, or give --build DIR"; exit 2; }
build="$(cd "$build" && pwd)"
# A fresh copy of the folder, less its builds, and the build's programs and the folders it copies
# beside them (not its own clutter: CMakeFiles, fetched sources, objects).
work="$(mktemp -d "$tmp_root/sieve-ci-XXXXXX")"
echo "copying   the Sieve folder and $build to $work"
(cd "$here" && tar -cf - --exclude=./build --exclude='./build-*' --exclude=./out --exclude=./release --exclude=./.vs --exclude='./ci/work*' .) | (mkdir -p "$work/Sieve" && cd "$work/Sieve" && tar -xf -) \
    || { echo "copying the Sieve folder to $work failed"; exit 2; }
mkdir -p "$work/Sieve/build" "$work/logs"
for e in "$build"/* "$build"/.[!.]*; do
    [ -e "$e" ] || continue
    # Nor what the programs saved there while you used them (the hallway's settings and filters,
    # the music room's, the chat logs): the steps run from the defaults, as on GitHub's runners.
    case "$(basename "$e")" in CMakeFiles|_deps|Testing|*.dir|x64|Win32|.ninja*|build.ninja|Makefile|*.vcxproj*|*.sln|sieve-hallway.ini|sieve-filters.ini|sieve-music.ini|sieve-favourites.sieve|chat-logs) continue ;; esac
    cp -R "$e" "$work/Sieve/build/"
done
failed=()
for n in "${chosen[@]}"; do
    start=$(date +%s)
    echo "running   $n (log: $work/logs/$n.log)"
    # Each command the step runs, as it starts, goes to its .trace (on its own descriptor, so no
    # check's output changes): when a step seems stuck, the trace's last line is where.
    if (cd "$work/Sieve" && BASH_XTRACEFD=9 SIEVE_CI_TRACE=1 bash -x "ci/steps/$n.sh" 9> "$work/logs/$n.trace") < /dev/null > "$work/logs/$n.log" 2>&1; then
        echo "ok        $n ($(( $(date +%s) - start )) s)"
    else
        echo "FAILED    $n ($(( $(date +%s) - start )) s): its last lines, from $work/logs/$n.log"
        tail -8 "$work/logs/$n.log" | sed 's/^/          /'
        echo "          the last command it ran: $(grep -v '::error::' "$work/logs/$n.trace" 2>/dev/null | tail -n 1)"
        failed+=("$n")
    fi
done
if [ ${#failed[@]} -eq 0 ] && [ "$keep" = 0 ]; then
    echo "all ${#chosen[@]} passed"
    remove_folder "$work" && echo "removed   $work"
    exit 0
fi
echo "${#failed[@]} of ${#chosen[@]} failed; the folder it ran in is kept: $work"
[ ${#failed[@]} -eq 0 ]
