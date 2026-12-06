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
        mutable_dashboard_file "${2##*/}" "$name" || return 1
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
    # fs-qnx6 snapshots the entire filesystem on checked fsync. Persist the
    # committed installation or completed rollback before retiring its journal.
    "$journalops" sync "$lock" || return 1
    "$ops" move "$lock" "$journal/finished-lock" || return 1
    "$journalops" sync "$journal/finished-lock" || return 1
    if test "$mode" = recover && ! exists "$journal/intent" &&
       ! exists "$journal/old-SupraLink" && ! exists "$journal/old-BoostDeck" &&
       owned_directory "$journal/ref-new" "$journal/new-SupraLink"; then
        rm -R "$journal/new-SupraLink" || return 1
    fi
    if test -d "$journal/ref-registry" && test ! -L "$journal/ref-registry"; then
        rm -R "$journal/ref-registry" || :
    fi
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
    case "$format" in SupraLink-v1|SupraLink-v2) ;; *) fail 'Unknown install journal.' ;; esac
    nonce=${id#GaugeDeck-}
    case "$nonce" in *[!0-9a-f]*|'') fail 'Invalid transaction id.' ;; esac
    test "$id" = "GaugeDeck-$nonce" && test "${#nonce}" = 16 || fail 'Invalid transaction id.'
    journal="${tx%/*}/$id"
    test -d "$journal" && test ! -L "$journal" && test ! -L "$plugins" || fail 'Invalid transaction directory.'
    if test "$format" = SupraLink-v1; then
        # Earlier installers do not take the kernel guard. Respect their owner
        # and claim the marker so that two generations cannot recover together.
        set -- "$journal"/owner-*
        test "$#" = 1 && test -d "$1" && test ! -L "$1" || fail 'Cannot identify the transaction owner.'
        pid=${1##*owner-}
        case "$pid" in *[!0-9]*|0|'') fail 'Invalid transaction owner.' ;; esac
        if test "$pid" != "$$"; then
            if kill -0 "$pid" 2>/dev/null; then fail 'Another installer is still active.'; fi
            "$ops" move "$1" "$journal/owner-$$" || fail 'Another recovery is in progress.'
        fi
    fi
    read -r current_format current < "$lock"
    test "$current_format" = "$format" && test "$current" = "$id" || fail 'Install lock changed.'
    restore || fail 'Recovery needs inspection. Backups and lock retained.'
    exit 0
fi

journal=$tx
( set -C; echo "SupraLink-v2 ${tx##*/}" > "$tx/journal-record" ) || exit 73
"$journalops" publish "$tx/journal-record" "$lock" || {
    code=$?
    echo 'Could not acquire the install journal.' >&2
    test "$code" != 73 || exit 73
    exit 1
}
mutation_started=false
finish_publication() {
    result=$?
    restore || fail 'Inspect the install lock and backups.'
    test "$result" != 0 || exit 0
    # Only this outcome authorizes removal of our private staging by the caller.
    if test "$mutation_started" = false; then exit 73; fi
    exit 1
}
trap finish_publication 0
trap 'exit 1' HUP INT TERM
test ! -L "$plugins"
mkdir -p "$plugins"
# The desktop parsed these manifests before staging. Read the current registry
# under the guard so a new or edited registration requires a fresh inspection.
find "$plugins" -name '*.manifest' -type f > "$tx/current-manifests"
while IFS= read -r manifest; do
    reference="$tx/ref-registry/${manifest#"$plugins"/}"
    test -f "$reference" && diff "$reference" "$manifest" >/dev/null ||
        fail 'Plugin registrations changed during preparation. Retry installation.'
done < "$tx/current-manifests"
for app in SupraLink BoostDeck; do
    if test -d "$tx/ref-$app"; then
        owned_directory "$tx/ref-$app" "$plugins/$app" || fail "$app changed during preparation."
    elif test "$app" = SupraLink && exists "$plugins/$app"; then
        fail 'SupraLink appeared during preparation.'
    fi
done
test -x "$tx/new-SupraLink/supralink-collector-qnx"
mutation_started=true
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
