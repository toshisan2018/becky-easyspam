#include "sender.h"
#include <string.h>
#include <ctype.h>

static int eqfrom(const char *s, size_t n) {
    return n == 4 && tolower((unsigned char)s[0]) == 'f' &&
        tolower((unsigned char)s[1]) == 'r' && tolower((unsigned char)s[2]) == 'o' &&
        tolower((unsigned char)s[3]) == 'm';
}
static int atom(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || strchr("!#$%&'*+-/=?^_`{|}~", c) != NULL;
}
static int mailbox(char *s, char out[255]) {
    size_t n = strlen(s), at = 0, i, label = 0;
    if (!n || n > 254) return 0;
    for (i = 0; i < n; ++i) if (s[i] == '@') { if (at) return 0; at = i; }
    if (!at || at > 64 || at + 1 >= n) return 0;
    for (i = 0; i < at; ++i) {
        if (s[i] == '.') { if (!i || i + 1 == at || s[i-1] == '.') return 0; }
        else if (!atom((unsigned char)s[i])) return 0;
    }
    for (i = at + 1; i < n; ++i) {
        unsigned char c = (unsigned char)s[i];
        if (c == '.') { if (!label || s[i-1] == '-') return 0; label = 0; }
        else {
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '-')) return 0;
            if ((!label && c == '-') || ++label > 63) return 0;
        }
    }
    if (!label || s[n-1] == '-') return 0;
    for (i = 0; i <= n; ++i) out[i] = (char)tolower((unsigned char)s[i]);
    return 1;
}
static int parse(char *raw, char out[255]) {
    char clean[2048], *start, *end, *left = NULL, *right = NULL;
    size_t j = 0, i;
    int quote = 0, escape = 0, comment = 0;
    for (i = 0; raw[i]; ++i) {
        unsigned char c = (unsigned char)raw[i];
        if (escape) { if (!comment) clean[j++] = (char)c; escape = 0; continue; }
        if (c == '\\' && (quote || comment)) { if (!comment) clean[j++] = (char)c; escape = 1; continue; }
        if (!quote && c == '(') { if (++comment > 16) return 0; continue; }
        if (comment) { if (c == ')') --comment; continue; }
        if (c == ')') return 0;
        if (c == '"') quote = !quote;
        if (c < 32 && c != '\t') return 0;
        clean[j++] = (char)c;
    }
    if (quote || escape || comment) return 0;
    clean[j] = 0;
    start = clean; while (*start == ' ' || *start == '\t') ++start;
    end = start + strlen(start);
    while (end > start && (end[-1] == ' ' || end[-1] == '\t')) --end;
    *end = 0;
    quote = 0; escape = 0;
    for (char *p = start; *p; ++p) {
        if (escape) { escape = 0; continue; }
        if (*p == '\\' && quote) { escape = 1; continue; }
        if (*p == '"') { quote = !quote; continue; }
        if (quote) continue;
        if (*p == '<') { if (left || right) return 0; left = p; }
        if (*p == '>') { if (!left || right) return 0; right = p; }
        if ((*p == ',' || *p == ';' || *p == ':') && !left) return 0;
        if (*p == '@' && !left) { /* bare address only if no angle form follows */ }
    }
    if (left) {
        if (!right) return 0;
        for (char *p = right + 1; *p; ++p) if (*p != ' ' && *p != '\t') return 0;
        /* A second bare address before <...> is ambiguous. */
        quote = 0; escape = 0;
        for (char *p = start; p < left; ++p) {
            if (escape) { escape = 0; continue; }
            if (*p == '\\' && quote) { escape = 1; continue; }
            if (*p == '"') quote = !quote;
            if (*p == '@' && !quote) return 0;
        }
        *right = 0; start = left + 1;
        while (*start == ' ' || *start == '\t') ++start;
        end = start + strlen(start);
        while (end > start && (end[-1] == ' ' || end[-1] == '\t')) --end;
        *end = 0;
    } else if (right) return 0;
    return mailbox(start, out);
}
int spam_sender(const char *message, char out[255]) {
    const char *p = message;
    size_t scanned = 0, used = 0;
    char from[2048];
    int found = 0, active = 0;
    out[0] = 0;
    if (!p) return 0;
    while (*p) {
        const char *line = p, *colon;
        size_t n = 0;
        while (*p && *p != '\n') { if (++scanned > 65536) return 0; ++p; ++n; }
        if (*p == '\n') { ++p; if (++scanned > 65536) return 0; }
        if (n && line[n-1] == '\r') --n;
        if (!n) break;
        if (*line == ' ' || *line == '\t') {
            if (active) {
                if (used + n + 1 >= sizeof(from)) return 0;
                from[used++] = ' '; memcpy(from + used, line, n); used += n;
            }
            continue;
        }
        active = 0;
        colon = (const char *)memchr(line, ':', n);
        if (colon && eqfrom(line, (size_t)(colon - line))) {
            if (found++) return 0;
            active = 1; used = n - (size_t)(colon + 1 - line);
            if (used >= sizeof(from)) return 0;
            memcpy(from, colon + 1, used);
        }
    }
    if (!found) return 0;
    from[used] = 0;
    return parse(from, out);
}
