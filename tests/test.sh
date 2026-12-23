#!/bin/sh
# Usage: tests/test.sh ./notes-test
# Everything happens in a temporary HOME. Your real notes are never touched.
set -u
bin=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
HOME=$(mktemp -d) || exit 1
export HOME
trap 'rm -rf "$HOME"' EXIT
unset VISUAL EDITOR
failures=0

# check <what> <expected exit code> <expected output, a pattern> <command...>
check() {
    what=$1 want=$2 pattern=$3
    shift 3
    output=$("$@" 2>&1 </dev/null)
    code=$?
    # shellcheck disable=SC2254
    case $output in $pattern) matched=1 ;; *) matched=0 ;; esac
    if [ "$code" = "$want" ] && [ "$matched" = 1 ]; then
        echo "ok    $what"
    else
        echo "FAIL  $what (exit $code, wanted $want): $output"
        failures=$((failures + 1))
    fi
}
piped() { printf "$1" | "$bin" add "$2"; }
exists() { [ -e "$HOME/notes/$1" ]; }
nl='
'

check "help" 0 "*Usage:*setfire*" "$bin" help
check "no command" 2 "*Usage:*" "$bin"
check "unknown command" 2 "bad command*" "$bin" dance
check "no HOME" 1 "*homeless*" env -u HOME "$bin" list
check "help without HOME" 0 "*Usage:*" env -u HOME "$bin" help
check "empty list" 0 "no notes yet*" "$bin" list

check "quick capture" 0 "added*" "$bin" add todo buy oat milk
check "capture appends" 0 "added*" "$bin" add todo call mum
check "view" 0 "buy oat milk${nl}call mum" "$bin" view todo
check "capture from a pipe" 0 "added*" piped 'one\ntwo' piped
check "pipe adds a last newline" 0 "added*" "$bin" add piped three
check "piped content" 0 "one${nl}two${nl}three" "$bin" view piped
printf 'unfinished' >"$HOME/notes/hand.txt"
check "append after a missing newline" 0 "added*" "$bin" add hand next
check "both lines intact" 0 "unfinished${nl}next" "$bin" view hand
check "empty input saves nothing" 1 "got no text*" "$bin" add nothing
check "no empty note left" 1 "" exists nothing.txt

for name in "" . .. ../evil a/b 'a b' 'x$(id)'; do
    check "bad name '$name'" 1 "nah bro*" "$bin" add "$name" text
done
check "too long a name" 1 "couldn't write*" "$bin" add "$(printf '%0300d' 0)" text

touch "$HOME/notes/fake.txt.bak" "$HOME/notes/.txt" "$HOME/notes/by hand.txt"
mkdir "$HOME/notes/folder.txt"
check "list is sorted, real notes only" 0 "by hand${nl}hand${nl}piped${nl}todo" "$bin" list
check "view a hand-made name" 0 "" "$bin" view "by hand"
check "view a missing note" 1 "no note called*" "$bin" view ghost
check "view a folder" 1 "no note called*" "$bin" view folder

check "search shows the line, any case" 0 "todo:1: buy oat milk" "$bin" search OAT Milk
check "search finds nothing" 1 "looked everywhere*" "$bin" search zebra
check "search for nothing" 1 "search for what*" "$bin" search ""
{ printf '%020000d' 0; echo needle; } | "$bin" add long >/dev/null
check "search very long lines" 0 "long:1: 0*needle" "$bin" search needle

check "setfire won't burn unasked" 1 "can't ask*" "$bin" setfire todo
check "note still there" 0 "" exists todo.txt
check "setfire -f" 0 "'todo' burned to ashes" "$bin" setfire -f todo
check "note gone" 1 "" exists todo.txt
check "setfire a missing note" 1 "no note called*" "$bin" setfire -f todo

# The editor and the y/N question need a terminal, which util-linux script can fake.
if script -qec true /dev/null </dev/null >/dev/null 2>&1; then
    on_tty() { printf "$1" | script -qec "$2" /dev/null; }
    printf '#!/bin/sh\necho "$1" >"$2"\n' >"$HOME/my editor"
    chmod +x "$HOME/my editor"
    export VISUAL="'$HOME/my editor' --wait" EDITOR=false
    check "VISUAL, with options" 0 "*in the books*" on_tty '' "'$bin' add edited"
    check "editor wrote the note" 0 "--wait" "$bin" view edited
    export VISUAL=
    check "falls back to EDITOR, reports failure" 1 "*'false' didn't work out*" on_tty '' "'$bin' add edited"
    export EDITOR=true
    check "editor quit without saving" 0 "*nothing saved*" on_tty '' "'$bin' add unsaved"
    check "setfire, answer no" 1 "*lives*" on_tty 'n\n' "'$bin' setfire edited"
    check "still there after no" 0 "" exists edited.txt
    check "setfire, answer yes" 0 "*burned to ashes*" on_tty 'y\n' "'$bin' setfire edited"
    check "gone after yes" 1 "" exists edited.txt
else
    echo "skip  editor and y/N tests: no util-linux 'script' here"
fi

[ "$failures" = 0 ] && echo "all good" || echo "$failures failed"
[ "$failures" = 0 ]
