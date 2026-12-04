#include "ui.h"
#include <stdarg.h>

bool g_json = false;
static char s_line[256];
static size_t s_line_n;

const char *jstr(const char *s)
{
    static char bufs[4][320];
    static int k;
    char *o = bufs[k = (k + 1) & 3];
    size_t n = 0;
    for (; *s && n < sizeof bufs[0] - 8; s++) {
        unsigned char ch = (unsigned char)*s;
        if (ch == '"' || ch == '\\') { o[n++] = '\\'; o[n++] = (char)ch; }
        else if (ch < 0x20) { n += snprintf(o + n, 8, "\\u%04x", ch); }
        else o[n++] = (char)ch;
    }
    o[n] = 0;
    return o;
}

static void emit_log_line()
{
    s_line[s_line_n] = 0;
    bool blank = true;
    for (size_t i = 0; i < s_line_n; i++) if (s_line[i] != ' ') { blank = false; break; }
    if (!blank) Serial.printf("{\"t\":\"log\",\"m\":\"%s\"}\n", jstr(s_line));
    s_line_n = 0;
}

void ui_flush_log()
{
    if (g_json && s_line_n) emit_log_line();
}

void ui_printf(const char *fmt, ...)
{
    char tmp[512];
    va_list ap; va_start(ap, fmt);
    vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    if (!g_json) { Serial.print(tmp); return; }
    for (const char *p = tmp; *p; p++) {
        if (*p == '\n') emit_log_line();
        else if (*p != '\r' && s_line_n < sizeof s_line - 1) s_line[s_line_n++] = *p;
    }
}

void ui_event(const char *fmt, ...)
{
    if (!g_json) return;
    ui_flush_log();
    char tmp[1024];
    va_list ap; va_start(ap, fmt);
    vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    Serial.print(tmp);
    Serial.print('\n');
}

const char *result_str(Result r)
{
    switch (r) {
    case R_PASS: return "PASS";
    case R_WARN: return "WARN";
    case R_FAIL: return "FAIL";
    case R_SKIP: return "SKIP";
    default:     return "----";
    }
}

void ui_flush_input()
{
    delay(5);
    while (Serial.available()) Serial.read();
}

bool ui_key_pressed()
{
    if (!Serial.available()) return false;
    ui_flush_input();
    return true;
}

int ui_read_line(char *buf, size_t len, uint32_t timeout_ms)
{
    size_t n = 0;
    uint32_t t0 = millis();
    for (;;) {
        while (Serial.available()) {
            int c = Serial.read();
            if (c == '\r' || c == '\n') {
                if (n == 0) continue;           /* ignore the LF of a CRLF pair and empty lines... */
                buf[n] = 0;
                return (int)n;
            }
            if ((c == 8 || c == 127) && n) { n--; continue; }
            if (c >= 32 && n < len - 1) buf[n++] = (char)c;
        }
        if (timeout_ms && millis() - t0 > timeout_ms) { buf[n] = 0; return -1; }
        delay(2);
    }
}

/* Like ui_read_line, but an empty line (just Enter) returns 0. */
static int read_line_allow_empty(char *buf, size_t len, uint32_t timeout_ms)
{
    size_t n = 0;
    uint32_t t0 = millis();
    for (;;) {
        while (Serial.available()) {
            int c = Serial.read();
            if (c == '\n' || c == '\r') {
                delay(3);
                if (Serial.peek() == '\n') Serial.read();   /* swallow CRLF */
                buf[n] = 0;
                return (int)n;
            }
            if ((c == 8 || c == 127) && n) { n--; continue; }
            if (c >= 32 && n < len - 1) buf[n++] = (char)c;
        }
        if (timeout_ms && millis() - t0 > timeout_ms) { buf[n] = 0; return -1; }
        delay(2);
    }
}

Result ui_ask_yn(const char *question, bool allow_repeat)
{
    char b[16];
    for (;;) {
        if (g_json) ui_event("{\"t\":\"ask\",\"k\":\"yn\",\"q\":\"%s\",\"r\":%d}", jstr(question), allow_repeat ? 1 : 0);
        else say("  ? %s [y/n/s%s]: ", question, allow_repeat ? "/r=repeat" : "");
        if (ui_read_line(b, sizeof b, 120000) < 0) { say("timeout\n"); return R_SKIP; }
        say("\n");
        char c = (char)tolower(b[0]);
        if (c == 'y') return R_PASS;
        if (c == 'n') return R_FAIL;
        if (c == 's') return R_SKIP;
        if (c == 'r' && allow_repeat) return R_NOTRUN;
    }
}

bool ui_wait_enter(const char *what)
{
    char b[16];
    ui_flush_input();
    if (g_json) ui_event("{\"t\":\"ask\",\"k\":\"enter\",\"q\":\"%s\"}", jstr(what));
    else say("  > %s\n    Press Enter to continue, or s + Enter to skip: ", what);
    int n = read_line_allow_empty(b, sizeof b, 300000);
    say("\n");
    return !(n < 0 || tolower(b[0]) == 's');
}

bool ui_ask_float(const char *question, float *out)
{
    char b[24];
    for (;;) {
        if (g_json) ui_event("{\"t\":\"ask\",\"k\":\"num\",\"q\":\"%s\"}", jstr(question));
        else say("  ? %s (s = skip): ", question);
        if (ui_read_line(b, sizeof b, 300000) < 0) { say("timeout\n"); return false; }
        say("\n");
        if (tolower(b[0]) == 's') return false;
        char *end;
        float v = strtof(b, &end);
        if (end != b) { *out = v; return true; }
    }
}
