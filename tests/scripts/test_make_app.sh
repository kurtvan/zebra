#!/bin/bash
# Tests scripts/make-app.sh on a tiny app of its own, in a temp folder with a space in its name:
# bundling, the self-contained check, and replacing an older bundle. Never touches /Applications.
# Run by ctest (label "scripts"): test_make_app.sh PATH_TO_MAKE_APP

make_app_script="$1"
info_plist="$(dirname "$make_app_script")/../src/app/macos/Info.plist.in"
source "$make_app_script"
trap - ERR # the refusals below are meant to fail

work="$(mktemp -d)/make app"
runner=""
clean_up() {
    [ -z "$runner" ] || kill "$runner" 2> /dev/null || true
    rm -rf "$(dirname "$work")"
}
trap clean_up EXIT
mkdir -p "$work/libs/Frame.framework/Versions/A/Resources"
cd "$work"

expect() { # NAME COMMAND...: passes when the command does
    local name="$1"
    shift
    ("$@") > output.txt 2>&1 || { echo "FAILED: $name"; cat output.txt; exit 1; }
    echo "ok: $name"
}

expect_refusal() { # NAME WORDS COMMAND...: passes when the command fails, saying WORDS
    local name="$1" words="$2"
    shift 2
    if ("$@") > output.txt 2>&1 < /dev/null || ! grep -qF -e "$words" output.txt; then
        echo "FAILED: $name"; cat output.txt; exit 1
    fi
    echo "ok: $name"
}

# A program that loads a library by its full path, one by @rpath through that library, and a
# framework whose links were flattened into copies, as an installed Syphon can have.
echo 'int inner(void) { return 1; }' > inner.c
echo 'int inner(void); int outer(void) { return inner(); }' > outer.c
echo 'int frame(void) { return 1; }' > frame.c
echo '#include <unistd.h>
int outer(void); int frame(void);
int main(int c, char** v) { if (c > 1) sleep(60); return outer() + frame() - 2; }' > zebra.c
framework=libs/Frame.framework
cc -dynamiclib inner.c -o libs/libinner.dylib -install_name @rpath/libinner.dylib
cc -dynamiclib outer.c libs/libinner.dylib -o libs/libouter.dylib \
    -install_name "$work/libs/libouter.dylib"
cc -dynamiclib frame.c -o $framework/Versions/A/Frame \
    -install_name @rpath/Frame.framework/Versions/A/Frame
sed 's/@[A-Z_]*@/Frame/; s/>zebra</>Frame</' "$info_plist" > $framework/Versions/A/Resources/Info.plist
cp -R $framework/Versions/A $framework/Versions/Current
cp -R $framework/Versions/A/ $framework/
cc zebra.c libs/libouter.dylib $framework/Versions/A/Frame -o zebra -Wl,-rpath,"$work/libs"

make_app() { # APP: bundles and signs the program above
    mkdir -p "$1/Contents/MacOS" "$1/Contents/Frameworks"
    sed "s/@GV_BUNDLE_ID@/com.kurtvan.zebra/" "$info_plist" > "$1/Contents/Info.plist"
    cp zebra "$1/Contents/MacOS/zebra"
    bundle_libraries "$1/Contents/MacOS/zebra" zebra "$1/Contents/Frameworks"
    look_only_in_bundle "$1/Contents/MacOS/zebra"
    sign_bundle "$1"
}

expect "bundles every library and signs" make_app Zebra.app
cp -R Zebra.app Leaky.app
cp zebra Leaky.app/Contents/MacOS/zebra
expect_refusal "the check finds a library outside the bundle" "loads $work/libs/libouter.dylib" \
    check_bundle Leaky.app
expect_refusal "a leaky app isn't installed" "self-contained" install_bundle Leaky.app Bad.app
expect "nothing of it is left" test ! -e Bad.app -a ! -e Bad.new.app

mv libs moved-away
expect "the bundle passes its check" check_bundle Zebra.app
expect "the bundle runs without the original libraries" Zebra.app/Contents/MacOS/zebra

cp -R Zebra.app Changed.app
echo changed > Changed.app/Contents/Info.plist
expect_refusal "the check finds a broken signature" "no valid signature" check_bundle Changed.app

cp -R Zebra.app New.app
"$work/Zebra.app/Contents/MacOS/zebra" wait &
runner=$!
sleep 1
expect_refusal "a running app isn't replaced" "Quit it" replace_bundle New.app Zebra.app
kill "$runner"
wait "$runner" 2> /dev/null || true
runner=""

expect_refusal "an app isn't replaced unasked" "--force" confirm_replacing Zebra.app 0
expect "--force doesn't ask" confirm_replacing Zebra.app 1
expect "installs a copy, then replaces it" \
    eval "install_bundle Zebra.app Installed.app && install_bundle Zebra.app Installed.app"
expect "the installed copy runs" Installed.app/Contents/MacOS/zebra
touch New.app/marker
expect "the new bundle takes the old one's place" replace_bundle New.app Zebra.app
expect "nothing of the old one is left" test -e Zebra.app/marker -a ! -e Zebra.old.app

plutil -replace CFBundleIdentifier -string com.example.zebra Zebra.app/Contents/Info.plist
expect_refusal "another app named Zebra is left alone" "another app" confirm_replacing Zebra.app 1
