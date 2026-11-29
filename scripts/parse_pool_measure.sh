#!/usr/bin/env bash
# Measures the parse pool of a built `taxbroker` against sequential parsing: runs the same report
# with TBR_PARSE_WORKERS=1 and TBR_PARSE_WORKERS=<workers>, one after the other in every pair of
# runs (so a slow moment of the machine hits both), and compares the written forms byte by byte.
# No Docker: it runs on the Windows and macOS runners (Git Bash and bash 3.2; perl and awk only).
# Synthetic data only (scripts/profile_input.sh).
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
repo_root="$(cd -- "$script_dir/.." && pwd)"

usage() {
    cat <<'USAGE'
Usage: parse_pool_measure.sh --bin <taxbroker> --out <dir> [--files N] [--rows N] [--runs N]
                             [--rounds N] [--workers N]

    Writes <dir>/summary.txt: the platform, the CPU count and, for each round, the median wall time
    of --runs runs with 1 worker and with --workers workers (default 4), and their ratio
    (workers / 1; below 1 the pool is faster). Defaults: --files 4, --rows 50000, --runs 5,
    --rounds 3. Exit code 1 when a run fails or a written form differs between the two modes.
USAGE
}

bin=""
out=""
files=4
rows=50000
runs=5
rounds=3
workers=4

while [[ $# -gt 0 ]]; do
    case "$1" in
        -h | --help)
            usage
            exit 0
            ;;
        --bin | --out)
            if [[ $# -lt 2 || -z "$2" ]]; then
                echo "$1 requires a path." >&2
                exit 2
            fi

            if [[ "$1" == "--bin" ]]; then
                bin="$2"
            else
                out="$2"
            fi

            shift 2
            ;;
        --files | --rows | --runs | --rounds | --workers)
            if [[ $# -lt 2 || ! "$2" =~ ^[1-9][0-9]{0,6}$ ]]; then
                echo "$1 requires a positive whole number." >&2
                exit 2
            fi

            case "$1" in
                --files) files="$2" ;;
                --rows) rows="$2" ;;
                --runs) runs="$2" ;;
                --rounds) rounds="$2" ;;
                --workers) workers="$2" ;;
            esac

            shift 2
            ;;
        *)
            echo "Unknown option: $1" >&2
            usage >&2
            exit 2
            ;;
    esac
done

if [[ -z "$bin" || -z "$out" ]]; then
    echo "--bin and --out are required." >&2
    usage >&2
    exit 2
fi

if [[ "$files" -gt 16 || "$workers" -gt 16 ]]; then
    echo "--files and --workers allow at most 16." >&2
    exit 2
fi

if [[ ! -f "$bin" ]]; then
    echo "The program does not exist: $bin" >&2
    exit 2
fi

# A path for the native program: Git Bash turns /d/a/x into D:/a/x; elsewhere it stays as it is.
native_path() {
    if command -v cygpath > /dev/null 2>&1; then
        cygpath -m "$1"
    else
        echo "$1"
    fi
}

mkdir -p "$out"
out="$(cd -- "$out" && pwd)"
bin="$(cd -- "$(dirname -- "$bin")" && pwd)/$(basename -- "$bin")"

work="$out/work"
rm -rf "$work"
mkdir -p "$work/input" "$work/logs" "$work/forms_1" "$work/forms_$workers"

taxpayer="$repo_root/tests/test_data/cli/taxpayer.json"
printf 'yes\n' > "$work/answers.txt"

trade_republic=()
number=1

while [[ "$number" -le "$files" ]]; do
    file="$work/input/trade_republic_${rows}_$number.csv"
    sh "$script_dir/profile_input.sh" "$file" "$rows" "$number"
    trade_republic+=("$(native_path "$file")")
    number=$((number + 1))
done

echo "==> Generated $files files of $rows rows."

cpus="$(nproc 2> /dev/null || sysctl -n hw.ncpu 2> /dev/null || echo "${NUMBER_OF_PROCESSORS:-unknown}")"
summary="$out/summary.txt"

{
    echo "platform: $(uname -s) $(uname -m)"
    echo "cpus: $cpus"
    echo "files: $files, rows per file: $rows, runs per mode and round: $runs, rounds: $rounds"
    echo "worker limits compared: 1 and $workers"
} > "$summary"

failed=false
identical=true

# Runs the report once with TBR_PARSE_WORKERS=$1 and prints the wall time in milliseconds.
# The answers come from a file, the program output goes to a file, and the time comes from perl.
run_once() {
    local mode="$1"
    local forms="$work/forms_$mode"
    local wall_file="$work/wall.txt"

    rm -rf "$forms"
    mkdir -p "$forms"

    TBR_PARSE_WORKERS="$mode" TBR_LOG_STDOUT=false TBR_LOG_FILE="$(native_path "$work/logs/run_$mode.log")" \
        perl -MTime::HiRes=gettimeofday,tv_interval -e '
            my $answers = shift @ARGV;
            my $wall_file = shift @ARGV;
            open(STDIN, "<", $answers) or die "answers: $!";
            my $t0 = [gettimeofday];
            my $status = system(@ARGV);
            my $ms = tv_interval($t0) * 1000;
            open(my $wall, ">", $wall_file) or die "wall: $!";
            printf $wall "%.0f\n", $ms;
            close($wall);
            exit($status == 0 ? 0 : 1);
        ' "$work/answers.txt" "$wall_file" "$(native_path "$bin")" report --year 2024 \
        --taxpayer "$(native_path "$taxpayer")" --out "$(native_path "$forms")" \
        --trade-republic "${trade_republic[@]}" \
        > "$work/cli_output_$mode.txt" 2> "$work/cli_error_$mode.txt" || return 1

    cat "$wall_file"
}

median() {
    printf '%s\n' "$@" | sort -n | awk '{ v[NR] = $1 } END { print v[int((NR + 1) / 2)] }'
}

# Every file written by one mode must be in the other mode, byte for byte.
forms_equal() {
    local one="$work/forms_1"
    local many="$work/forms_$workers"
    local name

    if [[ "$(cd "$one" && ls | sort)" != "$(cd "$many" && ls | sort)" ]]; then
        return 1
    fi

    for name in $(cd "$one" && ls); do
        if ! cmp -s "$one/$name" "$many/$name"; then
            return 1
        fi
    done

    return 0
}

round=1

while [[ "$round" -le "$rounds" ]]; do
    times_one=()
    times_many=()
    run=1

    while [[ "$run" -le "$runs" ]]; do
        if ! wall="$(run_once 1)"; then
            echo "==> A run with 1 worker failed; see $work/cli_error_1.txt." >&2
            failed=true
            break 2
        fi

        times_one+=("$wall")

        if ! wall="$(run_once "$workers")"; then
            echo "==> A run with $workers workers failed; see $work/cli_error_$workers.txt." >&2
            failed=true
            break 2
        fi

        times_many+=("$wall")

        if ! forms_equal; then
            identical=false
        fi

        run=$((run + 1))
    done

    median_one="$(median "${times_one[@]}")"
    median_many="$(median "${times_many[@]}")"
    ratio="$(awk -v a="$median_one" -v b="$median_many" 'BEGIN { printf "%.3f", b / a }')"

    echo "round $round: 1 worker $median_one ms, $workers workers $median_many ms, ratio $ratio" >> "$summary"
    echo "==> Round $round: 1 worker $median_one ms, $workers workers $median_many ms, ratio $ratio"
    round=$((round + 1))
done

if [[ "$failed" == true ]]; then
    echo "a run failed" >> "$summary"
fi

if [[ "$identical" == true ]]; then
    echo "forms identical: yes" >> "$summary"
else
    echo "forms identical: no" >> "$summary"
fi

cat "$summary"

if [[ "$failed" == true || "$identical" != true ]]; then
    exit 1
fi
