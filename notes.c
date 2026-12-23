#define _GNU_SOURCE /* strcasestr */
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define EXT ".txt"
#define MAX_PATH 4096

enum { OK = 0, FAILED = 1, BAD_USAGE = 2 };

static char notes_dir[MAX_PATH];

static int open_notes_dir(void) {
    const char *home = getenv("HOME");
    if (!home || !*home) {
        fprintf(stderr, "$HOME isn't set, so your notes are homeless. set it and try again\n");
        return 0;
    }
    int len = snprintf(notes_dir, sizeof(notes_dir), "%s/notes", home);
    if (len >= (int)sizeof(notes_dir)) {
        fprintf(stderr, "your $HOME path is way too long\n");
        return 0;
    }
    if (mkdir(notes_dir, 0700) != 0 && errno != EEXIST) {
        fprintf(stderr, "couldn't make %s: %s\n", notes_dir, strerror(errno));
        return 0;
    }
    return 1;
}

/* Anything that stays inside the notes folder can be opened. */
static int path_for_note(char *out, const char *name) {
    if (!*name || strspn(name, ".") == strlen(name) || strchr(name, '/')) {
        fprintf(stderr, "nah bro, '%s' isn't a note name\n", name);
        return 0;
    }
    if (snprintf(out, MAX_PATH, "%s/%s%s", notes_dir, name, EXT) >= MAX_PATH) {
        fprintf(stderr, "that name's way too long\n");
        return 0;
    }
    return 1;
}

/* New notes get plain names that are easy to type in any shell. */
static int is_tidy_name(const char *name) {
    return strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
                        "0123456789-_.") == strlen(name);
}

static int is_note(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static int find_note(char *path, const char *name) {
    if (!path_for_note(path, name)) return 0;
    if (is_note(path)) return 1;
    fprintf(stderr, "no note called '%s'. 'notes list' shows what you've got\n", name);
    return 0;
}

static int print_help(FILE *out) {
    fprintf(out,
            "Little text notes, kept in ~/notes\n"
            "\n"
            "Usage: notes <command> [args]\n"
            "Commands:\n"
            "  add <name>            Make a new note (or edit existing)\n"
            "  add <name> <text>     Tack a line onto a note, no editor\n"
            "  list                  Show all notes\n"
            "  view <name>           View a note\n"
            "  setfire <name>        Burn a note (with 🔥), asks first\n"
            "  setfire -f <name>     Burn it, no questions asked\n"
            "  search <text>         Find stuff across notes (any case)\n"
            "  help                  Show this help\n"
            "\n"
            "Examples:\n"
            "  notes add groceries oat milk\n"
            "  dmesg | notes add boot-log\n"
            "  notes search milk\n"
            "\n"
            "Notes open in $VISUAL, then $EDITOR, then nano.\n");
    return out == stdout ? OK : BAD_USAGE;
}

/* Joins words with spaces, so nobody has to quote them. Caller frees. */
static char *join(char **words, int count) {
    size_t size = 1;
    for (int i = 0; i < count; i++) size += strlen(words[i]) + 1;
    char *text = calloc(size, 1);
    if (!text) {
        fprintf(stderr, "out of memory\n");
        exit(FAILED);
    }
    char *end = text;
    for (int i = 0; i < count; i++) {
        if (i) *end++ = ' ';
        end = stpcpy(end, words[i]);
    }
    return text;
}

static int edit_note(const char *name, const char *path) {
    const char *editor = getenv("VISUAL");
    if (!editor || !*editor) editor = getenv("EDITOR");
    if (!editor || !*editor) editor = "nano";

    /* The shell lets $EDITOR hold options, like "code --wait". The path is
       passed separately, so the shell never interprets it. */
    char *command = join((char *[]){(char *)editor, "\"$1\""}, 2);
    pid_t pid = fork();
    if (pid == 0) {
        execl("/bin/sh", "sh", "-c", command, "sh", path, (char *)NULL);
        _exit(127);
    }
    free(command);

    int status = -1;
    if (pid > 0)
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    if (pid < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        fprintf(stderr, "'%s' didn't work out. pick an editor with: export EDITOR=vi\n", editor);
        return FAILED;
    }
    printf(is_note(path) ? "'%s' is in the books\n" : "nothing saved, no '%s' made\n", name);
    return OK;
}

/* Adds text to the end of a note, or all of stdin when text is NULL. */
static int append_note(const char *name, const char *path, const char *text) {
    char buf[8192];
    size_t len = text ? strlen(text) : fread(buf, 1, sizeof(buf), stdin);
    if (!len) {
        fprintf(stderr, "got no text, so nothing saved\n");
        return FAILED;
    }

    FILE *f = fopen(path, "a+");
    if (!f) {
        fprintf(stderr, "couldn't write '%s': %s\n", name, strerror(errno));
        return FAILED;
    }
    int last = '\n';
    if (fseek(f, -1, SEEK_END) == 0) last = fgetc(f);
    fseek(f, 0, SEEK_END);
    if (last != '\n') fputc('\n', f);

    const char *chunk = text ? text : buf;
    do {
        fwrite(chunk, 1, len, f);
        last = chunk[len - 1];
    } while (!text && (len = fread(buf, 1, sizeof(buf), stdin)) > 0);
    if (last != '\n') fputc('\n', f);

    int bad = ferror(f) || (!text && ferror(stdin));
    if (fclose(f) != 0 || bad) {
        fprintf(stderr, "couldn't save all of that to '%s'. check the note\n", name);
        return FAILED;
    }
    printf("added to '%s'\n", name);
    return OK;
}

static int add_note(const char *name, char **words, int count) {
    char path[MAX_PATH];
    if (!path_for_note(path, name)) return FAILED;
    if (!is_note(path) && !is_tidy_name(name)) {
        fprintf(stderr, "nah bro, that filename's sketchy. stick to letters, numbers, - _ and .\n");
        return FAILED;
    }
    if (count) {
        char *text = join(words, count);
        int result = append_note(name, path, text);
        free(text);
        return result;
    }
    return isatty(STDIN_FILENO) ? edit_note(name, path) : append_note(name, path, NULL);
}

/* Checks with stat, since some filesystems leave d_type blank. */
static int is_note_entry(const struct dirent *d) {
    size_t len = strlen(d->d_name), ext = strlen(EXT);
    if (len <= ext || strcmp(d->d_name + len - ext, EXT) != 0) return 0;
    char path[MAX_PATH + sizeof(d->d_name) + 1];
    snprintf(path, sizeof(path), "%s/%s", notes_dir, d->d_name);
    return is_note(path);
}

/* Calls each() with every note's name and path, in order. Returns the count, or -1. */
static int for_each_note(int (*each)(const char *, const char *, const char *),
                         const char *arg, int *hits) {
    struct dirent **found;
    int count = scandir(notes_dir, &found, is_note_entry, alphasort);
    if (count < 0) {
        fprintf(stderr, "couldn't open %s: %s\n", notes_dir, strerror(errno));
        return -1;
    }
    for (int i = 0; i < count; i++) {
        char path[MAX_PATH + sizeof(found[i]->d_name) + 1];
        snprintf(path, sizeof(path), "%s/%s", notes_dir, found[i]->d_name);
        found[i]->d_name[strlen(found[i]->d_name) - strlen(EXT)] = '\0';
        *hits += each(found[i]->d_name, path, arg);
        free(found[i]);
    }
    free(found);
    return count;
}

static int print_name(const char *name, const char *path, const char *arg) {
    (void)path;
    (void)arg;
    puts(name);
    return 1;
}

static int list_notes(void) {
    int hits = 0, count = for_each_note(print_name, NULL, &hits);
    if (count == 0) fprintf(stderr, "no notes yet. start one: notes add <name>\n");
    return count < 0 ? FAILED : OK;
}

static int view_note(const char *name) {
    char path[MAX_PATH];
    if (!find_note(path, name)) return FAILED;

    FILE *f = fopen(path, "r");
    if (!f) {
        fprintf(stderr, "couldn't read '%s': %s\n", name, strerror(errno));
        return FAILED;
    }
    char buf[8192];
    size_t len;
    while ((len = fread(buf, 1, sizeof(buf), f)) > 0) fwrite(buf, 1, len, stdout);
    int bad = ferror(f);
    fclose(f);
    if (bad) fprintf(stderr, "couldn't read all of '%s'\n", name);
    return bad ? FAILED : OK;
}

static void burn(void) {
    const char *frames[] = {
        "🔥        \n   🔥     \n      🔥  \n   🔥     \n🔥        \n",
        "   🔥     \n🔥    🔥  \n   🔥     \n🔥    🔥  \n   🔥     \n",
        "🔥🔥🔥🔥🔥\n🔥🔥🔥🔥🔥\n🔥🔥🔥🔥🔥\n🔥🔥🔥🔥🔥\n🔥🔥🔥🔥🔥\n"
    };
    const char *term = getenv("TERM");
    if (!isatty(STDOUT_FILENO) || !term || !strcmp(term, "dumb")) return;

    /* Redraws its own five lines, so the rest of your terminal survives the fire. */
    for (int i = 0; i < 5; i++) {
        printf("%s\033[J%s", i ? "\033[5A" : "", frames[i % 3]);
        fflush(stdout);
        nanosleep(&(struct timespec){.tv_nsec = 300000000}, NULL);
    }
    printf("\033[5A\033[J");
}

static int setfire(const char *name, int force) {
    char path[MAX_PATH];
    if (!find_note(path, name)) return FAILED;

    if (!force) {
        if (!isatty(STDIN_FILENO)) {
            fprintf(stderr, "can't ask you first, so not burning it. to skip asking: "
                            "notes setfire -f %s\n", name);
            return FAILED;
        }
        fprintf(stderr, "burn '%s' for good? you can't unburn a note [y/N] ", name);
        char answer[16];
        if (!fgets(answer, sizeof(answer), stdin) || (answer[0] != 'y' && answer[0] != 'Y')) {
            fprintf(stderr, "phew. '%s' lives\n", name);
            return FAILED;
        }
    }

    if (remove(path) != 0) {
        fprintf(stderr, "'%s' won't burn: %s\n", name, strerror(errno));
        return FAILED;
    }
    burn();
    printf("'%s' burned to ashes\n", name);
    return OK;
}

static int print_matches(const char *name, const char *path, const char *term) {
    FILE *f = fopen(path, "r");
    if (!f) {
        fprintf(stderr, "couldn't read '%s': %s\n", name, strerror(errno));
        return 0;
    }
    char *line = NULL;
    size_t size = 0;
    int hits = 0;
    for (long number = 1; getline(&line, &size, f) >= 0; number++) {
        if (!strcasestr(line, term)) continue;
        line[strcspn(line, "\r\n")] = '\0';
        printf("%s:%ld: %s\n", name, number, line);
        hits++;
    }
    free(line);
    fclose(f);
    return hits;
}

static int search_notes(char **words, int count) {
    char *term = join(words, count);
    int hits = 0, notes = -1;
    if (!*term)
        fprintf(stderr, "search for what, exactly?\n");
    else if ((notes = for_each_note(print_matches, term, &hits)) >= 0 && !hits)
        fprintf(stderr, "looked everywhere, no '%s'\n", term);
    free(term);
    return hits ? OK : FAILED;
}

int main(int argc, char **argv) {
    if (argc < 2) return print_help(stderr);

    const char *cmd = argv[1];
    if (!strcmp(cmd, "help") || !strcmp(cmd, "--help") || !strcmp(cmd, "-h"))
        return print_help(stdout);

    int force = argc == 4 && (!strcmp(argv[2], "-f") || !strcmp(argv[2], "--force"));
    int add = !strcmp(cmd, "add") && argc >= 3;
    int list = !strcmp(cmd, "list") && argc == 2;
    int view = !strcmp(cmd, "view") && argc == 3;
    int fire = !strcmp(cmd, "setfire") && (argc == 3 || force);
    int search = !strcmp(cmd, "search") && argc >= 3;
    if (!add && !list && !view && !fire && !search) {
        fprintf(stderr, "bad command or args\n\n");
        return print_help(stderr);
    }

    if (!open_notes_dir()) return FAILED;
    int result = add    ? add_note(argv[2], argv + 3, argc - 3)
                 : list ? list_notes()
                 : view ? view_note(argv[2])
                 : fire ? setfire(argv[argc - 1], force)
                        : search_notes(argv + 2, argc - 2);

    if (fflush(stdout) != 0 || ferror(stdout)) {
        fprintf(stderr, "couldn't print all of that\n");
        return FAILED;
    }
    return result;
}
