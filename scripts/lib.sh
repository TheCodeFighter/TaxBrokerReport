#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd -P -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
repo_root="$(cd -P -- "$script_dir/.." && pwd -P)"
compose_file="$repo_root/docker/docker-compose.yml"
dev_build_dir="$repo_root/build/dev"

ensure_uid_gid_env() {
    # Export UID for compose user mapping and provide a default GID if missing.
    export UID

    if [[ -z "${GID:-}" ]]; then
        GID="$(id -g)"
    fi

    export GID
}

ensure_build_tree_writable() {
    local build_dir="$repo_root/build"
    local current_user
    local current_group
    current_user="$(id -un)"
    current_group="$(id -gn)"

    if [[ ! -d "$build_dir" ]]; then
        return 0
    fi

    if [[ ! -w "$build_dir" ]]; then
        cat <<EOF >&2
==> Build directory is not writable by the current user.
==> Fix on the host:
    sudo chown -R $current_user:$current_group "$build_dir"
EOF
        return 1
    fi

    local ninja_log="$dev_build_dir/.ninja_log"
    if [[ -e "$ninja_log" && ! -w "$ninja_log" ]]; then
        cat <<EOF >&2
==> $ninja_log is not writable by the current user.
==> Fix on the host:
    sudo chown -R $current_user:$current_group "$build_dir"
EOF
        return 1
    fi
}

ensure_build_outputs_executable() {
    local build_dir="$dev_build_dir"

    if [[ ! -d "$build_dir" ]]; then
        return 0
    fi

    if [[ ! -w "$build_dir" ]]; then
        ensure_build_tree_writable
        return 1
    fi

    local server_path="$build_dir/src/taxbroker_server"
    if [[ -e "$server_path" && ! -x "$server_path" ]]; then
        chmod u+x "$server_path"
    fi

    find "$build_dir" -maxdepth 4 -type f -name "*_tests" ! -perm -u+x -exec chmod u+x {} +
}

resolve_log_file_path() {
    local log_path="${TBR_LOG_FILE:-}"

    if [[ -z "$log_path" ]]; then
        log_path="logs/taxbroker.log"
    fi

    if [[ "$log_path" == /var/log/taxbroker ]]; then
        log_path="$repo_root/logs"
    elif [[ "$log_path" == /var/log/taxbroker/* ]]; then
        log_path="$repo_root/logs/${log_path#/var/log/taxbroker/}"
    elif [[ "$log_path" == /workspace/* ]]; then
        log_path="$repo_root/${log_path#/workspace/}"
    elif [[ "$log_path" != /* ]]; then
        log_path="$repo_root/$log_path"
    fi

    echo "$log_path"
}

resolve_container_log_file_path() {
    local log_path="${TBR_LOG_FILE:-}"

    if [[ -z "$log_path" ]]; then
        echo "/var/log/taxbroker/taxbroker.log"
        return 0
    fi

    if [[ "$log_path" == /var/log/taxbroker/* || "$log_path" == /workspace/* ]]; then
        echo "$log_path"
        return 0
    fi

    if [[ "$log_path" != /* ]]; then
        echo "/workspace/$log_path"
        return 0
    fi

    if [[ "$log_path" == "$repo_root/"* ]]; then
        echo "/workspace/${log_path#$repo_root/}"
        return 0
    fi

    return 1
}

ensure_log_path_writable() {
    local log_path
    log_path="$(resolve_log_file_path)"
    local current_user
    local current_group
    current_user="$(id -un)"
    current_group="$(id -gn)"
    if [[ "$log_path" == /* && "$log_path" != "$repo_root"* ]]; then
        return 0
    fi
    local log_dir
    log_dir="$(dirname "$log_path")"

    if [[ ! -d "$log_dir" ]]; then
        cat <<EOF >&2
==> Log directory does not exist: $log_dir
==> Fix on the host:
    mkdir -p "$log_dir"
    sudo chown -R $current_user:$current_group "$log_dir"
EOF
        return 1
    fi

    if [[ ! -w "$log_dir" ]]; then
        cat <<EOF >&2
==> Log directory is not writable by the current user: $log_dir
==> Fix on the host:
    sudo chown -R $current_user:$current_group "$log_dir"
EOF
        return 1
    fi

    if [[ -e "$log_path" && ! -w "$log_path" ]]; then
        cat <<EOF >&2
==> Log file is not writable by the current user: $log_path
==> Fix on the host:
    sudo chown -R $current_user:$current_group "$log_dir"
EOF
        return 1
    fi
}

compose() {
    ensure_uid_gid_env
    # Docker would create a missing bind-mount folder as root, which run.sh then cannot write to.
    mkdir -p "$repo_root/logs"
    docker compose --project-directory "$repo_root/docker" -f "$compose_file" "$@"
}

ensure_dev_image() {
    # Scripts never build the image on their own; that happens only on an explicit request.
    if ! docker image inspect taxbrokerreport-dev >/dev/null 2>&1; then
        echo "==> The taxbrokerreport-dev image is missing. Build it with: scripts/build.sh image" >&2
        return 1
    fi
}

ensure_dev_build_exists() {
    if [[ ! -f "$dev_build_dir/build.ninja" ]]; then
        echo "==> build/dev contains no build. Build it with: scripts/build.sh dev" >&2
        return 1
    fi
}

reset_build_dir() {
    # Every check starts from an empty build tree, so local results match CI.
    # The container removes and recreates it: files in it are owned by the container user.
    local build_name="$1"

    echo "==> Removing build/$build_name for a build from scratch..."
    compose run --rm -T dev sh -c \
        'rm -rf -- "/workspace/build/$1" && mkdir -p "/workspace/build/$1"' sh "$build_name"
}

retry_configure() {
    # Runs a CMake configure command up to three times. FetchContent downloads the dependencies
    # from GitHub during the configure, and CMake gives up at once on an HTTP error such as a 504.
    local attempt
    local wait_seconds

    for attempt in 1 2 3; do
        if "$@"; then
            return 0
        fi

        if [[ "$attempt" -eq 3 ]]; then
            break
        fi

        wait_seconds=$((attempt == 1 ? 30 : 90))
        echo "==> Configure failed (attempt $attempt of 3), maybe a dependency download." \
            "Retrying in $wait_seconds s..." >&2
        sleep "$wait_seconds"
    done

    echo "==> Configure failed 3 times." >&2
    return 1
}

prepare_dev_build() {
    # Builds build/dev from scratch, or with "true" uses it as it is and compiles nothing.
    local reuse_build="$1"

    if [[ "$reuse_build" == true ]]; then
        ensure_dev_image
        ensure_build_tree_writable
        ensure_dev_build_exists
        echo "==> Reusing build/dev as it is; nothing is compiled."
    else
        "$script_dir/build.sh" dev
    fi

    ensure_build_outputs_executable
}

resolve_path() {
    # Prints the absolute path of $1 (relative paths start at the current folder). It replaces
    # "realpath -m", which macOS does not have: the path is walked part by part, a symbolic link is
    # replaced by its target before the next part, so ".." goes up from the target of a link, and
    # the path does not need to exist. Only bash 3.2 and POSIX tools are used.
    local rest="$1"
    local resolved=""
    local hops=0
    local part
    local candidate
    local link

    if [[ "$rest" != /* ]]; then
        rest="$PWD/$rest"
    fi

    while [[ -n "$rest" ]]; do
        part="${rest%%/*}"
        if [[ "$rest" == */* ]]; then
            rest="${rest#*/}"
        else
            rest=""
        fi

        case "$part" in
            "" | .) continue ;;
            ..)
                resolved="${resolved%/*}"
                continue
                ;;
        esac

        candidate="$resolved/$part"
        if [[ -L "$candidate" && "$hops" -lt 40 ]]; then
            hops=$((hops + 1))
            link="$(readlink "$candidate")"
            if [[ "$link" == /* ]]; then
                resolved=""
            fi
            rest="$link/$rest"
        else
            resolved="$candidate"
        fi
    done

    echo "${resolved:-/}"
}

host_cpu_count() {
    # The number of CPUs of the host (Linux has nproc, macOS only sysctl).
    nproc 2>/dev/null || sysctl -n hw.ncpu
}

is_windows_drive_path() {
    # True for a path on a Windows drive seen from WSL, such as /mnt/c/Users/x/repo.
    [[ "$1" == /mnt/[a-zA-Z]/* || "$1" == /mnt/[a-zA-Z] ]]
}

launch_opener() {
    # Prints how this host opens the launch file in the default browser, or fails when it cannot:
    #   open       macOS
    #   wslview    WSL with wslu installed
    #   explorer   WSL with the Windows explorer.exe (and wslpath to turn the path into a Windows one)
    #   xdg-open   Linux
    if [[ "$(uname -s)" == "Darwin" ]]; then
        if command -v open >/dev/null 2>&1; then
            echo open
            return 0
        fi
        return 1
    fi

    if [[ -n "${WSL_DISTRO_NAME:-}" ]]; then
        if command -v wslview >/dev/null 2>&1; then
            echo wslview
            return 0
        fi
        if command -v explorer.exe >/dev/null 2>&1 && command -v wslpath >/dev/null 2>&1; then
            echo explorer
            return 0
        fi
    fi

    if command -v xdg-open >/dev/null 2>&1; then
        echo xdg-open
        return 0
    fi

    return 1
}

launch_opener_available() {
    launch_opener >/dev/null
}

open_launch_file() {
    # Opens the launch file in the default browser of the host. The link is never an argument:
    # it stays inside the file.
    local file="$1"
    local opener

    if ! opener="$(launch_opener)"; then
        return 1
    fi

    case "$opener" in
        open) open "$file" ;;
        wslview) wslview "$file" ;;
        # explorer.exe returns 1 even when it opened the file, so its status is ignored.
        explorer) explorer.exe "$(wslpath -w "$file")" || true ;;
        *) xdg-open "$file" ;;
    esac
}
