/*
 * config.h - Minimal key=value configuration
 *
 * Format:  key = value\n  (one per line, # for comments, blank lines skipped)
 * Example: output_mode = ds4
 *          ls_deadzone = 0.15
 */
#ifndef CONFIG_H
#define CONFIG_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct { char k[64]; char v[256]; } cfg_pair_t;

typedef struct {
    cfg_pair_t *pairs;
    int         count;
    int         cap;
} config_t;

/* Load key=value pairs from file. Returns NULL if file doesn't exist. */
config_t *config_load(const char *path);

/* Save pairs to file. Returns 0 on success. */
int       config_save(const config_t *cfg, const char *path);

/* Get string value for key. Returns NULL if not found. */
const char *config_get(const config_t *cfg, const char *key);

/* Typed getters with fallback */
int         config_get_int(const config_t *cfg, const char *key, int def);
float       config_get_float(const config_t *cfg, const char *key, float def);
bool        config_get_bool(const config_t *cfg, const char *key, bool def);

/* Set (or update) a key=value pair */
void        config_set(config_t *cfg, const char *key, const char *value);
void        config_set_int(config_t *cfg, const char *key, int val);
void        config_set_float(config_t *cfg, const char *key, float val);

/* Remove a key */
void        config_remove(config_t *cfg, const char *key);

/* Allocate empty config */
config_t   *config_new(void);

/* Free config */
void        config_free(config_t *cfg);

/* Get default config file path (exe_dir/config.txt, portable).
 * Writes to buf (max len bytes). Returns buf. */
char       *config_default_path(char *buf, int len);

#ifdef __cplusplus
}
#endif
#endif
