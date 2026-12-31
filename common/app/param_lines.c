#include "param_lines.h"

#include <string.h>
#include <syslog.h>

#define PARAM_LINES_RETRY_S 5
#define PARAM_LINES_TRIES 5
#define PARAM_LINES_MISSED_S 5

typedef struct {
    AXParameter *handle;
    gchar *name;
    gchar *value; /* the last one the app was told about */
    AXParameterCallback *callback;
    gpointer user_data;
} Registered;

static GHashTable *first_values; /* name -> value at param_lines_watch */
static GSList *registered;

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

static guint repair_tries; /* left; 0: no repair is planned */

static gboolean repair_soon(gpointer handle) {
    if (param_lines_repair(handle) > 0)
        repair_tries = 0;
    else
        repair_tries--;
    return repair_tries > 0 ? G_SOURCE_CONTINUE : G_SOURCE_REMOVE;
}

void param_lines_changed(AXParameter *handle, const gchar *value) {
    if (!handle || !value || !strpbrk(value, "\r\n"))
        return;
    if (repair_tries == 0)
        g_timeout_add_seconds(PARAM_LINES_RETRY_S, repair_soon, handle);
    repair_tries = PARAM_LINES_TRIES;
}

static void note_first_values(AXParameter *handle) {
    first_values = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    GList *names = ax_parameter_list(handle, NULL);
    for (GList *item = names; item; item = item->next) {
        const gchar *full = item->data;
        const gchar *dot = strrchr(full, '.');
        const gchar *name = dot ? dot + 1 : full;
        gchar *value = NULL;
        if (ax_parameter_get(handle, name, &value, NULL))
            g_hash_table_insert(first_values, g_strdup(name), g_strdup(value ? value : ""));
        g_free(value);
    }
    g_list_free_full(names, g_free);
}

static void on_change(const gchar *name, const gchar *value, gpointer data) {
    Registered *entry = data;
    g_free(entry->value);
    entry->value = g_strdup(value ? value : "");
    param_lines_changed(entry->handle, value);
    entry->callback(name, value, entry->user_data);
}

static gboolean report_missed(gpointer handle) {
    for (GSList *item = registered; item; item = item->next) {
        Registered *entry = item->data;
        gchar *value = NULL;
        if (ax_parameter_get(handle, entry->name, &value, NULL) && g_strcmp0(entry->value, value ? value : "") != 0) {
            /* Never the value: it may be a password. */
            syslog(LOG_INFO, "setting %s was changed while the app started", entry->name);
            on_change(entry->name, value ? value : "", entry);
        }
        g_free(value);
    }
    return G_SOURCE_REMOVE;
}

/* Starts the wait only now that the main loop runs: until then nothing is
 * reported, however long the app needs to start. */
static gboolean loop_started(gpointer handle) {
    g_timeout_add_seconds(PARAM_LINES_MISSED_S, report_missed, handle);
    return G_SOURCE_REMOVE;
}

void param_lines_watch(AXParameter *handle) {
    if (!handle)
        return;
    param_lines_repair(handle);
    note_first_values(handle);
    g_idle_add(loop_started, handle);
}

gboolean param_lines_register(AXParameter *handle, const gchar *name, AXParameterCallback *callback,
                              gpointer user_data, GError **error) {
    Registered *entry = g_new0(Registered, 1);
    entry->handle = handle;
    entry->name = g_strdup(name);
    entry->callback = callback;
    entry->user_data = user_data;
    const gchar *first = first_values ? g_hash_table_lookup(first_values, name) : NULL;
    if (first)
        entry->value = g_strdup(first);
    else /* added by the app after param_lines_watch */
        ax_parameter_get(handle, name, &entry->value, NULL);
    registered = g_slist_prepend(registered, entry);
    return ax_parameter_register_callback(handle, name, on_change, entry, error);
}
