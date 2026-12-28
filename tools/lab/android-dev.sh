# (sourced) The Android device the lab's scripts test on: an emulator of ours, yremote-ui, made and started when it is not
# there and stopped again when this run started it; or SERIAL's. TYPE: debug, or lab (the release as it is). WORDS: zh-CN, the app's
# language; DARK=1; SIZE_DP="1280x800": a tablet's screen (all three put back at the end).
SDK=${ANDROID_HOME:-/opt/homebrew/share/android-commandlinetools}
[ -d "$SDK/platform-tools" ] || SDK=$HOME/Library/Android/sdk
export ANDROID_HOME=$SDK
[ -n "${JAVA_HOME:-}" ] || export JAVA_HOME=/opt/homebrew/opt/openjdk@21/libexec/openjdk.jdk/Contents/Home   # (AGP 9.5 does not build with 27)
TYPE=${TYPE:-debug}
AVD=yremote-ui
MINE=
SERIAL=${SERIAL:-emulator-5580}
adb_() { "$SDK/platform-tools/adb" -s "$SERIAL" "$@"; }

dev_size() { adb_ shell wm size "${1:-reset}"; adb_ shell wm density "$([ -n "${1:-}" ] && echo 160 || echo reset)"; }     # <w x h>, none: its own

dev_start() {
    if ! adb_ get-state > /dev/null 2>&1; then
        [ "$SERIAL" = emulator-5580 ] || { echo "$SERIAL is not attached"; return 1; }
        if [ ! -d "$HOME/.android/avd/$AVD.avd" ]; then
            echo no | "$SDK/cmdline-tools/latest/bin/avdmanager" create avd -n $AVD -k "system-images;android-35;google_apis;arm64-v8a" -d pixel_8 > /dev/null 2>&1
            sed -i '' 's/hw.gpu.enabled=no/hw.gpu.enabled=yes/; s/^hw.keyboard=no/hw.keyboard=yes/' "$HOME/.android/avd/$AVD.avd/config.ini" || return 1
        fi
        MINE=1
        "$SDK/emulator/emulator" -avd $AVD -port 5580 -no-window -no-audio -no-boot-anim -no-snapshot -gpu host > "${TMPDIR:-/tmp}/yremote-emulator.log" 2>&1 &
        for i in $(seq 120); do [ "$(adb_ shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = 1 ] && break; sleep 1; done
        [ $i -lt 120 ] || return 1
    fi
    adb_ shell settings put secure immersive_mode_confirmations confirmed
    adb_ shell cmd uimode night "$([ -n "${DARK:-}" ] && echo yes || echo no)" > /dev/null
    # (what a run before this one put back may not have been written yet when its emulator was stopped)
    if [ -n "${SIZE_DP:-}" ]; then dev_size "$SIZE_DP"; elif [ "$SERIAL" = emulator-5580 ]; then dev_size; fi
    [ "$SERIAL" != emulator-5580 ] || adb_ shell settings put secure show_ime_with_hard_keyboard 1
}
dev_stop() {
    [ -z "${SIZE_DP:-}" ] || dev_size
    [ -z "${DARK:-}" ] || adb_ shell cmd uimode night no > /dev/null
    [ -z "${WORDS:-}" ] || adb_ shell cmd locale set-app-locales best.yai.yremote --user 0 --locales "''" > /dev/null
    [ -z "$MINE" ] || adb_ emu kill > /dev/null 2>&1
}

dev_install() {
    local T=$(tr '[:lower:]' '[:upper:]' <<< "${TYPE:0:1}")${TYPE:1} O=$ROOT/apps/android
    "$ROOT/tools/build-phone.sh" android > "$S/engine.log" 2>&1 || return 1     # (gradle does not build it)
    (cd "$O" && ./gradlew -q ":app:assemble$T" ":uitest:assemble$T") > "$S/gradle.log" 2>&1 || return 1
    adb_ install -r "$O/app/build/outputs/apk/$TYPE/app-$TYPE.apk" > "$S/install.log" 2>&1 && adb_ install -r "$O/uitest/build/outputs/apk/$TYPE/uitest-$TYPE.apk" >> "$S/install.log" 2>&1 || return 1
    adb_ shell cmd locale set-app-locales best.yai.yremote --user 0 --locales "${WORDS:-en-US}" > /dev/null
}

# <test> [name value]...: one test of AppTest; its pictures to $SHOTS
dev_test() {
    local t=$1 a=" -e lang ${WORDS:-en-US}" D=/sdcard/Android/media/best.yai.yremote.uitest; shift
    while [ $# -gt 1 ]; do a="$a -e $1 '$2'"; shift 2; done
    adb_ shell "rm -f $D/*.png $D/*.xml"
    adb_ shell "am instrument -w -e class best.yai.yremote.uitest.AppTest#$t $a best.yai.yremote.uitest/androidx.test.runner.AndroidJUnitRunner" > "$S/test-$t.log" 2>&1
    [ -z "${SHOTS:-}" ] || { mkdir -p "$SHOTS"; adb_ pull "$D/." "$SHOTS/" > /dev/null 2>&1; }
    if grep -q "^OK (1 test)" "$S/test-$t.log"; then echo "$(basename "$0" .sh): $t: ok"; else
        echo "$(basename "$0" .sh): $t: FAILED"; grep -vE "^\s+at (android|java|androidx|org.junit|com.android)|^$" "$S/test-$t.log" | cut -c1-240 | head -12
        adb_ logcat -d | grep -A12 "FATAL EXCEPTION\|Fatal signal" | cut -c1-200 | tail -30; return 1
    fi
}
