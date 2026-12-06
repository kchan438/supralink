# Runs on the head unit. The caller sets tx, plugins, lock, ops and mode.
# Only the shell owning the journal may publish, restore or release it.
exists() { test -e "$1" || test -L "$1"; }
fail() { echo "$*" >&2; exit 1; }

same_files() {
    reference=$1
    directory=$2
    test -d "$directory" && test ! -L "$directory" || return 1
    for ref in "$reference"/*; do
        file="$directory/${ref##*/}"
        test -f "$file" && test ! -L "$file" && diff "$ref" "$file" >/dev/null || return 1
    done
}

owned_directory() {
    same_files "$1" "$2" || return 1
    for file in "$2"/* "$2"/.[!.]* "$2"/..?*; do
        exists "$file" || continue
        test -f "$file" && test -r "$file" && test ! -L "$file" || return 1
        name=${file##*/}
        test ! -f "$1/$name" || continue
        case "$name" in
            gateway-ip.txt|supralink.prefs|tire-profile) ;;
            supralink.prefs.tmp|tire-profile.??????) test "${2##*/}" = SupraLink || return 1 ;;
            *) return 1 ;;
        esac
    done
}

restore() {
    if test -f "$journal/intent" && ! test -f "$journal/committed"; then
        if ! exists "$journal/new-SupraLink"; then
            if test "$mode" = recover; then
                owned_directory "$journal/ref-new" "$plugins/SupraLink" || return 1
            fi
            "$ops" move "$plugins/SupraLink" "$journal/new-SupraLink" || return 1
        fi
        for app in SupraLink BoostDeck; do
            if exists "$journal/old-$app"; then
                test -d "$journal/old-$app" && test ! -L "$journal/old-$app" || return 1
                if test "$mode" = recover; then
                    same_files "$journal/ref-$app" "$journal/old-$app" || return 1
                fi
                "$ops" move "$journal/old-$app" "$plugins/$app" || return 1
            fi
        done
    fi
    "$ops" move "$lock" "$journal/finished-lock" || return 1
    # The verified backup directories stay available. Comparison copies are
    # temporary and can otherwise consume several megabytes per update.
    for ref in "$journal/ref-new" "$journal/ref-SupraLink" "$journal/ref-BoostDeck"; do
        if test -d "$ref" && test ! -L "$ref"; then
            rm -f "$ref"/* && "$ops" unlock "$ref" || :
        fi
    done
    return 0
}

if test "$mode" = recover; then
    exists "$lock" || exit 0
    test -f "$lock" && test ! -L "$lock" || fail 'An existing installation lock requires inspection.'
    read -r format id < "$lock"
    test "$format" = SupraLink-v1 || fail 'Unknown install journal.'
    nonce=${id#GaugeDeck-}
    case "$nonce" in *[!0-9a-f]*|'') fail 'Invalid transaction id.' ;; esac
    test "$id" = "GaugeDeck-$nonce" && test "${#nonce}" = 16 || fail 'Invalid transaction id.'
    journal="${tx%/*}/$id"
    test -d "$journal" && test ! -L "$journal" && test ! -L "$plugins" || fail 'Invalid transaction directory.'
    set -- "$journal"/owner-*
    test "$#" = 1 && test -d "$1" && test ! -L "$1" || fail 'Cannot identify the transaction owner.'
    pid=${1##*owner-}
    case "$pid" in *[!0-9]*|0|'') fail 'Invalid transaction owner.' ;; esac
    if test "$pid" != "$$"; then
        if kill -0 "$pid" 2>/dev/null; then fail 'Another installer is still active.'; fi
        "$ops" move "$1" "$journal/owner-$$" || fail 'Another recovery is in progress.'
    fi
    # The owner marker can outlive its lock. Never act on a subsequent transaction.
    read -r format current < "$lock"
    test "$format" = SupraLink-v1 && test "$current" = "$id" || fail 'Install lock changed.'
    restore || fail 'Recovery needs inspection. Backups and lock retained.'
    exit 0
fi

journal=$tx
mkdir "$tx/owner-$$"
# Noclobber creates the lock exclusively and also refuses an older directory lock.
( set -C; echo "SupraLink-v1 ${tx##*/}" > "$lock" ) || fail 'Another install has acquired the lock.'
trap 'restore || { echo "Inspect the install lock and backups." >&2; exit 1; }' 0
trap 'exit 1' HUP INT TERM
test ! -L "$plugins"
mkdir -p "$plugins"
for app in SupraLink BoostDeck; do
    if test -d "$tx/ref-$app"; then
        owned_directory "$tx/ref-$app" "$plugins/$app" || fail "$app changed during preparation."
    elif test "$app" = SupraLink && exists "$plugins/$app"; then
        fail 'SupraLink appeared during preparation.'
    fi
done
test -x "$tx/new-SupraLink/supralink-collector-qnx"
: > "$tx/intent"
for app in SupraLink BoostDeck; do
    if test -d "$tx/ref-$app"; then "$ops" move "$plugins/$app" "$tx/old-$app"; fi
done
for pref in tire-profile supralink.prefs; do
    for backup in "$tx/old-SupraLink" "$tx/old-BoostDeck"; do
        file="$backup/$pref"
        test ! -L "$file"
        test -e "$file" || continue
        test -f "$file"
        cat "$file" > "$tx/new-SupraLink/$pref"
        chmod 644 "$tx/new-SupraLink/$pref"
        break
    done
done
"$ops" move "$tx/new-SupraLink" "$plugins/SupraLink"
same_files "$tx/ref-new" "$plugins/SupraLink" || fail 'Published dashboard readback failed.'
: > "$tx/committed"
