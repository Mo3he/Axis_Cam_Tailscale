#include "param_lines.h"

#include <string.h>
#include <syslog.h>

#define PARAM_LINES_INTERVAL_S 30

gchar *param_lines_clean(const gchar *value) {
    if (!value || !strpbrk(value, "\r\n"))
        return NULL;
    const gchar *start = value;
    const gchar *end = value + strlen(value);
    while (start < end && (*start == '\r' || *start == '\n'))
        start++;
    while (end > start && (end[-1] == '\r' || end[-1] == '\n'))
        end--;
    GString *out = g_string_sized_new((gsize)(end - start));
    for (const gchar *p = start; p < end; p++) {
        if (*p == '\r' || *p == '\n') {
            while (p + 1 < end && (p[1] == '\r' || p[1] == '\n'))
                p++;
            g_string_append_c(out, ',');
        } else {
            g_string_append_c(out, *p);
        }
    }
    /* Copy out: g_string_free(out, FALSE) needs a newer glib on some runtimes. */
    gchar *result = g_strdup(out->str);
    g_string_free(out, TRUE);
    return result;
}

guint param_lines_repair(AXParameter *handle) {
    if (!handle)
        return 0;
    GError *error = NULL;
    GList *names = ax_parameter_list(handle, &error);
    if (error) {
        syslog(LOG_WARNING, "cannot list parameters: %s", error->message);
        g_error_free(error);
        return 0;
    }
    guint repaired = 0;
    for (GList *item = names; item; item = item->next) {
        const gchar *full = item->data;
        const gchar *dot = strrchr(full, '.');
        const gchar *name = dot ? dot + 1 : full;
        gchar *value = NULL;
        if (!ax_parameter_get(handle, name, &value, NULL)) {
            g_free(value);
            continue;
        }
        gchar *clean = param_lines_clean(value);
        g_free(value);
        if (!clean)
            continue;
        if (ax_parameter_set(handle, name, clean, TRUE, &error)) {
            /* Never the value: it may be a password. */
            syslog(LOG_WARNING,
                   "removed a line break from setting %s: AXIS OS cannot keep one "
                   "across an upgrade",
                   name);
            repaired++;
        } else {
            syslog(LOG_WARNING, "cannot remove a line break from setting %s: %s", name,
                   error ? error->message : "unknown error");
            g_clear_error(&error);
        }
        g_free(clean);
    }
    g_list_free_full(names, g_free);
    return repaired;
}

static gboolean param_lines_tick(gpointer handle) {
    param_lines_repair(handle);
    return G_SOURCE_CONTINUE;
}

void param_lines_watch(AXParameter *handle) {
    if (!handle)
        return;
    param_lines_repair(handle);
    g_timeout_add_seconds(PARAM_LINES_INTERVAL_S, param_lines_tick, handle);
}
