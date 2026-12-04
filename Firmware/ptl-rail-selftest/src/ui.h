/* Operator console over USB CDC: line input, prompts, result bookkeeping. */
#pragma once
#include <Arduino.h>

enum Result : uint8_t { R_NOTRUN = 0, R_PASS, R_WARN, R_FAIL, R_SKIP };
const char *result_str(Result r);

/* Reads one line (CR or LF terminated). Returns length, or -1 on timeout. timeout_ms = 0 waits forever. */
int  ui_read_line(char *buf, size_t len, uint32_t timeout_ms);
/* Drop anything already typed. */
void ui_flush_input();
/* True if a key was pressed (consumes it). */
bool ui_key_pressed();

/* y -> PASS, n -> FAIL, s -> SKIP, r -> returns R_NOTRUN so the caller can repeat. */
Result ui_ask_yn(const char *question, bool allow_repeat = false);
/* Waits for Enter. Returns false if the operator typed 's' (skip). */
bool ui_wait_enter(const char *what);
/* Asks for a number. Returns false on skip/timeout. */
bool ui_ask_float(const char *question, float *out);

/* ---- Output ----
 * Text mode (default): say() prints to the terminal as-is.
 * JSON mode ("@json" command, used by the web test station): every output line becomes
 *   {"t":"log","m":"..."} and prompts/results become their own JSON events, one per line. */
extern bool g_json;
void ui_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void ui_flush_log();                                    /* emit a pending partial log line */
void ui_event(const char *fmt, ...) __attribute__((format(printf, 1, 2)));  /* JSON mode only, one line */
const char *jstr(const char *s);                        /* JSON-escape into a rotating static buffer */

#define say(...)   ui_printf(__VA_ARGS__)
