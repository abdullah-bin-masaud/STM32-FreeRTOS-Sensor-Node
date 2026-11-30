#ifndef CLI_H
#define CLI_H
#include <stdint.h>

/* Command-line interface over UART. Parsing is separated from the actions so it is unit-testable. */
typedef enum {
    CMD_NONE = 0, CMD_HELP, CMD_STATUS, CMD_SET_HIGH, CMD_SET_LOW, CMD_SET_PERIOD, CMD_MODE_TEXT, CMD_MODE_BIN,
    CMD_STATS, CMD_ERROR
} cmd_id_t;

typedef struct {
    cmd_id_t id;
    int32_t value;   /* centi-degC for thresholds, ms for period */
} cmd_t;

/* Parse one line, e.g. "set high 30.5", "period 500", "mode bin". */
cmd_t cli_parse(const char *line);
/* "-12.34" -> -1234. Returns 0 on success. */
int parse_centi(const char *s, int32_t *out);
#endif
