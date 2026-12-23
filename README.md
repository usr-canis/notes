# notes

For people who live in a terminal and want to jot something down and find it again without leaving it. One small C program, plain text files, no database.

```
$ notes add groceries oat milk
added to 'groceries'
$ notes search milk
groceries:1: oat milk
$ notes setfire groceries
burn 'groceries' for good? you can't unburn a note [y/N] y
'groceries' burned to ashes
```

## Install

Needs a C compiler and `make`, on Linux or macOS.

```sh
git clone https://github.com/usr-canis/notes
cd notes
make
sudo make install
```

To install just for yourself: `make install PREFIX="$HOME/.local"`. To remove it: `sudo make uninstall`. Your notes stay.

## Use

| Command | What it does |
| --- | --- |
| `notes add <name>` | Open a note in your editor, new or existing |
| `notes add <name> <text>` | Add a line to the end of a note, no editor |
| `some-command \| notes add <name>` | Add a command's output to the end of a note |
| `notes list` | Show all notes, sorted |
| `notes view <name>` | Print a note |
| `notes setfire <name>` | Delete a note, after asking. There is no undo |
| `notes setfire -f <name>` | Delete without asking, for scripts |
| `notes search <text>` | Show every matching line as `note:line: text`, in any case |
| `notes help` | Show the help |

Notes open in `$VISUAL`, then `$EDITOR`, then `nano`.

Notes are ordinary files, `~/notes/<name>.txt`, so you can back them up, sync them or edit them with anything else. Names of new notes use letters, numbers, `-`, `_` and `.`.

Exit codes: `0` worked, `1` didn't (including no search matches, or saying no to the fire), `2` wrong command or arguments.

## Test

```sh
make test
```

This builds with AddressSanitizer and runs `tests/test.sh` in a temporary home folder. Your real notes are never touched. The editor and y/N tests need the `script` command from util-linux and are skipped without it.

## Limits

- Notes are not encrypted.
- Ignoring case in search works for unaccented letters only.
- No subfolders or tags.
