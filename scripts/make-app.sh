#!/bin/bash
# Makes Zebra.app: builds Release, puts the program, its libraries and its files in one bundle that
# needs neither Homebrew nor the build folder, signs it for this Mac (ad hoc) and checks it.
# Works with macOS's bash 3.2 and BSD tools. Tested by tests/scripts/test_make_app.sh.
#
# usage: scripts/make-app.sh [--install] [--force] [--build-dir DIR]
#   writes DIR/Zebra.app. DIR is build-release unless given, and must be a Release build.
#   --install  also copies it to /Applications, asking before it replaces a Zebra.app there.
#   --force    with --install: replaces it without asking.

set -Eeuo pipefail

readonly app_rpath="@executable_path/../Frameworks"
log=/dev/null # every tool's own output; main() points it at the build folder

fail() {
    echo "make-app.sh: $1" >&2
    exit 1
}

# --- Building ---

read_cmake_setting() { sed -nE "s/^$2:[A-Z]+=(.*)/\1/p" "$1/CMakeCache.txt"; }

build_program() {
    local build_dir="$1"
    echo "building (a first build takes a few minutes)"

    if [ ! -f "$build_dir/CMakeCache.txt" ]; then
        cmake -S . -B "$build_dir" -DCMAKE_BUILD_TYPE=Release >> "$log" 2>&1 \
            || fail "configuring failed. Full log: $log"
    fi

    local build_type
    build_type="$(read_cmake_setting "$build_dir" CMAKE_BUILD_TYPE)"
    [ "$build_type" = Release ] || fail "$build_dir is a $build_type build, not a Release one."

    if ! cmake --build "$build_dir" --target zebra -j "$(sysctl -n hw.ncpu)" >> "$log" 2>&1; then
        grep -E "error:|Undefined symbols|ld: " "$log" | head -n 20 >&2 || true
        fail "the build failed. Full log: $log"
    fi
}

# --- Libraries ---

# The libraries `file` loads that don't come with macOS, as written in it.
list_outside_libraries() {
    otool -L "$1" | sed -nE 's/^[[:space:]]+(.*) \(compatibility.*/\1/p' \
        | { grep -vE '^(/System/|/usr/lib/)' || true; }
}

list_rpaths() {
    otool -l "$1" | sed -nE '/LC_RPATH/,/ path /s/^ *path (.*) \(offset [0-9]+\)$/\1/p'
}

# Where a library goes in Contents/Frameworks: a framework keeps its folders.
name_in_bundle() {
    case "$1" in
        *.framework/*) echo "$1" | sed -E 's|.*/([^/]+\.framework/)|\1|' ;;
        *) basename "$1" ;;
    esac
}

# The file behind a library's name in the built program, which finds @rpath ones in its rpaths.
find_library() {
    local library="$1" program="$2" folder
    if [ -f "$library" ]; then
        echo "$library"
        return
    fi

    while IFS= read -r folder; do
        if [ -f "$folder/${library#@rpath/}" ]; then
            echo "$folder/${library#@rpath/}"
            return
        fi
    done < <(list_rpaths "$program")
    fail "can't find the library $library"
}

# Copies the framework version holding `source` and links to it as macOS expects. An installed
# framework can have lost its links (each a full copy instead), which codesign refuses.
copy_framework() {
    local source="$1" name="$2" frameworks="$3"
    local framework="$frameworks/${name%%/*}" version_folder part
    version_folder="$(dirname "$source")"
    local version="${version_folder##*/}"

    mkdir -p "$framework/Versions"
    ditto "$version_folder" "$framework/Versions/$version"
    rm -rf "$framework/Versions/$version/Headers" "$framework/Versions/$version/Modules"
    ln -s "$version" "$framework/Versions/Current"
    for part in Resources "$(basename "$source")"; do
        ln -s "Versions/Current/$part" "$framework/$part"
    done
}

copy_library() {
    local source="$1" name="$2" frameworks="$3"
    case "$name" in
        *.framework/*) copy_framework "$source" "$name" "$frameworks" ;;
        *) cp -L "$source" "$frameworks/$name" ;;
    esac
    chmod u+w "$frameworks/$name"
    install_name_tool -id "@rpath/$name" "$frameworks/$name" 2>> "$log"
}

# Copies every outside library `file` loads into the bundle, and theirs, and makes `file` load
# those copies. `program` is the built program, whose rpaths say where the libraries are now.
bundle_libraries() {
    local file="$1" program="$2" frameworks="$3" library name source
    while IFS= read -r library; do
        name="$(name_in_bundle "$library")"
        if [ ! -f "$frameworks/$name" ]; then
            source="$(find_library "$library" "$program")"
            copy_library "$source" "$name" "$frameworks"
            bundle_libraries "$frameworks/$name" "$program" "$frameworks"
        fi
        install_name_tool -change "$library" "@rpath/$name" "$file" 2>> "$log"
    done < <(list_outside_libraries "$file")
}

look_only_in_bundle() {
    local file="$1" folder
    while IFS= read -r folder; do
        install_name_tool -delete_rpath "$folder" "$file" 2>> "$log"
    done < <(list_rpaths "$file")
    install_name_tool -add_rpath "$app_rpath" "$file" 2>> "$log"
}

# --- The bundle ---

list_programs_and_libraries() {
    find "$1/Contents/MacOS" "$1/Contents/Frameworks" -type f -print0 \
        | xargs -0 file | sed -nE 's/^(.*): +Mach-O.*/\1/p'
}

# The oldest macOS that everything in the bundle runs on.
find_minimum_macos() {
    list_programs_and_libraries "$1" | while IFS= read -r file; do
        otool -l "$file" | awk '$1 == "minos" { print $2 }'
    done | sort -V | tail -n 1
}

copy_resources() {
    local build_dir="$1" resources="$2" folder
    [ -f "$build_dir/src/web/zebra-player.js" ] \
        || fail "the web player wasn't built. Install Node.js, delete $build_dir and try again."

    for folder in fonts web; do
        cp -R "$build_dir/src/$folder" "$resources/$folder"
    done
    # From the source: a build folder keeps shaders that have since been renamed or removed.
    mkdir "$resources/shaders"
    cp assets/shaders/*.fs "$resources/shaders/"
    cp assets/icon/Zebra.icns "$resources/Zebra.icns"
}

# Libraries first: signing the app seals their signatures into its own.
sign_bundle() {
    local app="$1" library
    xattr -cr "$app" # codesign refuses files with Finder information
    for library in "$app"/Contents/Frameworks/*; do
        codesign --force --sign - "$library" 2>> "$log"
    done
    codesign --force --sign - "$app" 2>> "$log"
}

assemble_bundle() {
    local build_dir="$1" app="$2"
    local contents="$app/Contents" program="$build_dir/src/zebra"
    rm -rf "$app"
    mkdir -p "$contents/MacOS" "$contents/Frameworks" "$contents/Resources"

    cp "$program" "$contents/MacOS/zebra"
    bundle_libraries "$contents/MacOS/zebra" "$program" "$contents/Frameworks"
    look_only_in_bundle "$contents/MacOS/zebra"
    copy_resources "$build_dir" "$contents/Resources"

    cp "$build_dir/Info.plist" "$contents/Info.plist"
    plutil -insert LSMinimumSystemVersion -string "$(find_minimum_macos "$app")" \
        "$contents/Info.plist"
    sign_bundle "$app"
}

# --- Checking ---

# Prints what `file` (in the bundle `app`) would look for outside the bundle and macOS.
list_outside_paths() {
    local app="$1" file="$2" library
    while IFS= read -r library; do
        case "$library" in
            @rpath/*) [ -f "$app/Contents/Frameworks/${library#@rpath/}" ] && continue ;;
        esac
        echo "loads $library"
    done < <(list_outside_libraries "$file")

    list_rpaths "$file" | { grep -vxF "$app_rpath" || true; } | sed 's/^/looks for libraries in /'

    # Paths in the code: libraries opened while running, files read from the source folder.
    strings -a "$file" | { grep -F -e /opt/homebrew -e /usr/local/ -e "$PWD/" || true; } \
        | sed 's/^/mentions /'
}

check_bundle() {
    local app="$1" file problems=""
    while IFS= read -r file; do
        problems+="$(list_outside_paths "$app" "$file" | sed "s|^|  ${file##*/} |"; echo .)"
        problems="${problems%.}" # the dot keeps the last line's newline
    done < <(list_programs_and_libraries "$app")
    [ -z "$problems" ] || fail "$app isn't self-contained:
$problems"

    # sdl2-compat, Homebrew's newer SDL2, opens SDL3 while running, which no library list shows.
    if grep -qs libSDL3 "$app"/Contents/Frameworks/libSDL2*; then
        fail "this SDL2 needs SDL3 while running, and this script doesn't bundle SDL3 yet."
    fi

    codesign --verify --deep --strict "$app" 2>> "$log" || fail "$app has no valid signature."
}

# --- Putting it in place ---

stop_if_running() {
    local app="$1"
    [ -f "$app/Contents/MacOS/zebra" ] || return 0
    if lsof -a -d txt -t -- "$app/Contents/MacOS/zebra" > /dev/null 2>&1; then
        fail "Zebra is running from $app. Quit it, then run this again."
    fi
}

# Moves the finished bundle `new` to `app`. An older one is only removed once the new one is there.
replace_bundle() {
    local new="$1" app="$2" old="${2%.app}.old.app"
    stop_if_running "$app"
    rm -rf "$old"
    if [ -e "$app" ]; then
        mv "$app" "$old"
    fi

    if ! mv "$new" "$app"; then
        [ ! -e "$old" ] || mv "$old" "$app"
        fail "couldn't write $app."
    fi
    rm -rf "$old"
}

# Whether `app` may be replaced: it is a Zebra, it isn't running, and the user agrees.
confirm_replacing() {
    local app="$1" force="$2" id answer
    [ -e "$app" ] || return 0

    id="$(plutil -extract CFBundleIdentifier raw "$app/Contents/Info.plist" 2>/dev/null || true)"
    [ "$id" = com.kurtvan.zebra ] || fail "$app is another app. Move it away first."
    stop_if_running "$app"
    [ "$force" = 0 ] || return 0

    [ -t 0 ] || fail "$app is already there. Add --force to replace it."
    read -r -p "Replace $app? [y/N] " answer
    case "$answer" in
        y | Y | yes) ;;
        *) fail "stopped; $app is unchanged." ;;
    esac
}

install_bundle() {
    local built="$1" app="$2"
    local copy="${app%.app}.new.app"
    rm -rf "$copy"
    ditto "$built" "$copy" || fail "couldn't write to $(dirname "$app")."
    if ! (check_bundle "$copy"); then
        rm -rf "$copy" # else a second, broken Zebra stays beside the installed one
        exit 1
    fi
    replace_bundle "$copy" "$app"
}

main() {
    local install=0 force=0 build_dir=build-release installed=/Applications/Zebra.app
    while [ $# -gt 0 ]; do
        case "$1" in
            --install) install=1 ;;
            --force) force=1 ;;
            --build-dir)
                [ $# -gt 1 ] || fail "--build-dir needs a folder"
                shift
                build_dir="$1" ;;
            *) fail "unknown option $1" ;;
        esac
        shift
    done

    cd "$(dirname "${BASH_SOURCE[0]}")/.."
    mkdir -p "$build_dir"
    build_dir="$(cd "$build_dir" && pwd)"
    log="$build_dir/make-app.log"
    : > "$log"
    trap 'echo "make-app.sh: stopped by an error. Full log: $log" >&2' ERR

    # Asked before the build, so nobody waits for it only to be asked.
    local app="$build_dir/Zebra.app" new="$build_dir/Zebra.new.app"
    stop_if_running "$app"
    if [ "$install" = 1 ]; then
        confirm_replacing "$installed" "$force"
    fi

    build_program "$build_dir"
    assemble_bundle "$build_dir" "$new"
    check_bundle "$new"
    replace_bundle "$new" "$app"
    local size
    size="$(du -sh "$app" | cut -f1 | tr -d ' ')"
    echo "made $app ($size, needs macOS $(find_minimum_macos "$app") or newer)"

    if [ "$install" = 1 ]; then
        install_bundle "$app" "$installed"
        echo "installed $installed"
    fi
}

# Sourced by its test, which calls the functions on bundles of its own.
if [ "${BASH_SOURCE[0]}" = "$0" ]; then
    main "$@"
fi
