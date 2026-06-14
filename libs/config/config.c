/*
 * config.c - Minimal key=value configuration (no dependencies)
 */
#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

#define INIT_CAP 16

config_t *config_new(void)
{
    config_t *c = (config_t *)calloc(1, sizeof(*c));
    if (!c) return NULL;
    c->cap = INIT_CAP;
    c->pairs = (cfg_pair_t *)calloc(c->cap, sizeof(cfg_pair_t));
    if (!c->pairs) { free(c); return NULL; }
    return c;
}

void config_free(config_t *c)
{
    if (!c) return;
    free(c->pairs);
    free(c);
}

const char *config_get(const config_t *c, const char *key)
{
    if (!c || !key) return NULL;
    for (int i = 0; i < c->count; i++)
        if (!strcmp(c->pairs[i].k, key))
            return c->pairs[i].v;
    return NULL;
}

int config_get_int(const config_t *c, const char *key, int def)
{
    const char *v = config_get(c, key);
    return v ? atoi(v) : def;
}

float config_get_float(const config_t *c, const char *key, float def)
{
    const char *v = config_get(c, key);
    return v ? (float)atof(v) : def;
}

bool config_get_bool(const config_t *c, const char *key, bool def)
{
    const char *v = config_get(c, key);
    if (!v) return def;
    return !strcmp(v, "true") || !strcmp(v, "1") || !strcmp(v, "yes");
}

void config_set(config_t *c, const char *key, const char *value)
{
    if (!c || !key || !value) return;
    /* Update existing */
    for (int i = 0; i < c->count; i++) {
        if (!strcmp(c->pairs[i].k, key)) {
            strncpy(c->pairs[i].v, value, sizeof(c->pairs[i].v) - 1);
            return;
        }
    }
    /* Grow if needed */
    if (c->count >= c->cap) {
        int nc = c->cap * 2;
        cfg_pair_t *np = (cfg_pair_t *)realloc(c->pairs, nc * sizeof(cfg_pair_t));
        if (!np) return;
        c->pairs = np;
        c->cap = nc;
    }
    /* Add new */
    strncpy(c->pairs[c->count].k, key, sizeof(c->pairs[0].k) - 1);
    strncpy(c->pairs[c->count].v, value, sizeof(c->pairs[0].v) - 1);
    c->count++;
}

void config_set_int(config_t *c, const char *key, int val)
{
    char buf[32];
    snprintf(buf, sizeof(buf), "%d", val);
    config_set(c, key, buf);
}

void config_set_float(config_t *c, const char *key, float val)
{
    char buf[32];
    snprintf(buf, sizeof(buf), "%.4f", (double)val);
    config_set(c, key, buf);
}

void config_remove(config_t *c, const char *key)
{
    if (!c || !key) return;
    for (int i = 0; i < c->count; i++) {
        if (!strcmp(c->pairs[i].k, key)) {
            /* Shift remaining pairs down */
            memmove(&c->pairs[i], &c->pairs[i + 1],
                    (c->count - i - 1) * sizeof(cfg_pair_t));
            c->count--;
            return;
        }
    }
}

config_t *config_load(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) return NULL;
    config_t *c = config_new();
    if (!c) { fclose(f); return NULL; }
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        /* Strip trailing newline */
        size_t len = strlen(line);
        while (len > 0 && (line[len-1] == '\n' || line[len-1] == '\r'))
            line[--len] = '\0';
        /* Skip blank lines and comments */
        char *s = line;
        while (*s == ' ' || *s == '\t') s++;
        if (!*s || *s == '#') continue;
        /* Split key = value */
        char *eq = strchr(s, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k = s;
        char *v = eq + 1;
        /* Trim key */
        char *ke = k + strlen(k) - 1;
        while (ke >= k && (*ke == ' ' || *ke == '\t')) *ke-- = '\0';
        /* Trim value */
        while (*v == ' ' || *v == '\t') v++;
        char *ve = v + strlen(v) - 1;
        while (ve >= v && (*ve == ' ' || *ve == '\t')) *ve-- = '\0';
        /* Strip optional quotes */
        if (*v == '"' && ve > v && *ve == '"') { v++; *ve = '\0'; }
        config_set(c, k, v);
    }
    fclose(f);
    return c;
}

int config_save(const config_t *c, const char *path)
{
    if (!c || !path) return -1;
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    for (int i = 0; i < c->count; i++)
        fprintf(f, "%s = %s\n", c->pairs[i].k, c->pairs[i].v);
    fclose(f);
    return 0;
}

char *config_default_path(char *buf, int len)
{
#ifdef _WIN32
    wchar_t wbuf[MAX_PATH];
    GetModuleFileNameW(NULL, wbuf, MAX_PATH);
    wchar_t *slash = wcsrchr(wbuf, L'\\');
    if (slash) *(slash + 1) = L'\0';
    wcscat_s(wbuf, MAX_PATH, L"procon2win.ini");
    WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, buf, len, NULL, NULL);
#else
    /* Linux: exe-relative path */
    char tmp[4096];
    ssize_t n = readlink("/proc/self/exe", tmp, sizeof(tmp) - 1);
    if (n > 0) {
        tmp[n] = '\0';
        char *slash = strrchr(tmp, '/');
        if (slash) *(slash + 1) = '\0';
        snprintf(buf, len, "%sprocon2win.ini", tmp);
    } else {
        snprintf(buf, len, "./procon2win.ini");
    }
#endif
    return buf;
}
