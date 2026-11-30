#include "cli.h"

#include <ctype.h>
#include <string.h>

int parse_centi(const char *s, int32_t *out) {
    int neg = 0, digits = 0, frac = 0;
    int32_t v = 0;
    while (*s == ' ') s++;
    if (*s == '-' || *s == '+') neg = (*s++ == '-');
    for (; isdigit((unsigned char)*s); s++, digits++) {
        if (v > 2000000) return -1;
        v = v * 10 + (*s - '0');
    }
    v *= 100;
    if (*s == '.') {
        s++;
        if (isdigit((unsigned char)*s)) { v += (*s++ - '0') * 10; frac++; }
        if (isdigit((unsigned char)*s)) { v += (*s++ - '0'); frac++; }
        while (isdigit((unsigned char)*s)) s++;  /* ignore extra precision */
    }
    while (*s == ' ') s++;
    if ((digits == 0 && frac == 0) || *s != '\0') return -1;
    *out = neg ? -v : v;
    return 0;
}

static const char *word(const char *s, const char *w) {
    size_t n = strlen(w);
    while (*s == ' ') s++;
    if (strncmp(s, w, n) == 0 && (s[n] == ' ' || s[n] == '\0')) return s + n;
    return 0;
}

cmd_t cli_parse(const char *line) {
    cmd_t c = {CMD_ERROR, 0};
    const char *rest;
    while (*line == ' ') line++;
    if (*line == '\0') { c.id = CMD_NONE; return c; }
    if (word(line, "help")) c.id = CMD_HELP;
    else if (word(line, "status")) c.id = CMD_STATUS;
    else if (word(line, "stats")) c.id = CMD_STATS;
    else if ((rest = word(line, "mode"))) {
        if (word(rest, "text")) c.id = CMD_MODE_TEXT;
        else if (word(rest, "bin")) c.id = CMD_MODE_BIN;
    } else if ((rest = word(line, "set"))) {
        const char *v;
        if ((v = word(rest, "high")) && parse_centi(v, &c.value) == 0) c.id = CMD_SET_HIGH;
        else if ((v = word(rest, "low")) && parse_centi(v, &c.value) == 0) c.id = CMD_SET_LOW;
    } else if ((rest = word(line, "period"))) {
        int32_t centi;
        if (parse_centi(rest, &centi) == 0 && centi % 100 == 0 && centi >= 10000 && centi <= 6000000) {
            c.id = CMD_SET_PERIOD;   /* 100 ms .. 60 s */
            c.value = centi / 100;
        }
    }
    return c;
}
