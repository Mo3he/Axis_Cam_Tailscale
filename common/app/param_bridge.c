// Copyright (c) 2024, Weston Blieden
// SPDX-License-Identifier: BSD-3-Clause

/*
 * ACAP parameter bridge for Tailscale VPN: mirrors axparameter values into
 * CONFIG_FILE, runs Tailscale_VPN_run as a child and restarts it on changes.
 * Build with -DHAS_PROXY_PORTS for the userspace variants; ROOT has no proxy.
 */

#include <axsdk/axparameter.h>
#include <glib-unix.h>
#include <gio/gio.h>
#include <stdbool.h>
#include <syslog.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>

#include "param_lines.h"

#define APP_NAME      "Tailscale_VPN"
#define CONFIG_FILE   "/usr/local/packages/Tailscale_VPN/localdata/params.conf"
#define RUN_SCRIPT    "/usr/local/packages/Tailscale_VPN/Tailscale_VPN_run"
#define SENTINEL_FILE "/usr/local/packages/Tailscale_VPN/localdata/authkey_clear"

#ifdef HAS_PROXY_PORTS
#define RUN_SCRIPT_VARIANT "standard"
#else
#define RUN_SCRIPT_VARIANT "root"
#endif

/* Owner-only from creation; fchmod also tightens a file left by an older build. */
static FILE *fopen_private(const char *path, const char *mode) {
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) return NULL;
    if (fchmod(fd, 0600) < 0) {
        int saved_errno = errno;
        close(fd);
        errno = saved_errno;
        return NULL;
    }
    FILE *f = fdopen(fd, mode);
    if (!f) close(fd);
    return f;
}

static AXParameter *g_ax_handle  = NULL;
static pid_t child_pid = -1;
static guint reload_timer_id = 0;

static char *cfg_custom_server   = NULL;
static char *cfg_auth_key        = NULL;
#ifdef HAS_PROXY_PORTS
static char *cfg_http_proxy_port = NULL;
static char *cfg_socks5_port     = NULL;
#endif
static char *cfg_accept_dns      = NULL;
static char *cfg_accept_routes   = NULL;
static char *cfg_advertise_routes = NULL;
static char *cfg_exit_node       = NULL;
static char *cfg_exit_node_lan   = NULL;
static char *cfg_send_logs       = NULL;

static void cache_set(char **field, const char *value) {
    if (!value) return;
    free(*field);
    *field = strdup(value);
}

static const char *cache_get(char **field, const char *fallback) {
    return (*field && **field) ? *field : fallback;
}

/* In-place upgrades don't always register new manifest params (param.cgi then
 * 404s); ax_parameter_add fails harmlessly if the param already exists. */
static void ensure_param(AXParameter *handle, const char *name, const char *def) {
    GError *err = NULL;
    if (!ax_parameter_add(handle, name, def, "string", &err)) {
        if (err) g_error_free(err);
    }
}

/* ── child process management ──────────────────────────────────────────── */

static void stop_child(void) {
    if (child_pid <= 0)
        return;
    /* The child leads its own process group; signal the whole group so
     * helper processes never orphan. */
    kill(-child_pid, SIGTERM);
    kill(child_pid, SIGTERM);
    for (int i = 0; i < 30; i++) {
        int status;
        if (waitpid(child_pid, &status, WNOHANG) == child_pid) {
            kill(-child_pid, SIGKILL);
            child_pid = -1;
            return;
        }
        usleep(100000);
    }
    syslog(LOG_WARNING, "child did not exit in 3 s, sending SIGKILL");
    kill(-child_pid, SIGKILL);
    kill(child_pid, SIGKILL);
    waitpid(child_pid, NULL, 0);
    child_pid = -1;
}

static void start_child(void) {
    stop_child();
    pid_t pid = fork();
    if (pid < 0) {
        syslog(LOG_ERR, "fork failed: %s", strerror(errno));
        return;
    }
    if (pid == 0) {
        setpgid(0, 0);
        execl(RUN_SCRIPT, RUN_SCRIPT, RUN_SCRIPT_VARIANT, NULL);
        syslog(LOG_ERR, "execl %s failed: %s", RUN_SCRIPT, strerror(errno));
        _exit(1);
    }
    setpgid(pid, pid); /* race-free: also set from the parent */
    child_pid = pid;
    syslog(LOG_INFO, "started %s (pid %d)", RUN_SCRIPT, child_pid);
}

/* ── watchdog ────────────────────────────────────────────────────────────── */

static gboolean watchdog_cb(gpointer G_GNUC_UNUSED data) {
    if (child_pid > 0) {
        int status;
        pid_t ret = waitpid(child_pid, &status, WNOHANG);
        if (ret == child_pid) {
            int exit_code = WEXITSTATUS(status);
            syslog(LOG_WARNING, "child exited (status %d), restarting", exit_code);
            child_pid = -1;
            /* Legacy AuthKey clear: the run script only exits 0 from its TERM/INT trap. */
            if (exit_code == 0 && g_ax_handle && cfg_auth_key && *cfg_auth_key) {
                GError *err = NULL;
                if (ax_parameter_set(g_ax_handle, "AuthKey", "", TRUE, &err)) {
                    free(cfg_auth_key); cfg_auth_key = strdup("");
                    syslog(LOG_INFO, "AuthKey cleared after successful auth");
                } else {
                    syslog(LOG_WARNING, "failed to clear AuthKey: %s",
                           err ? err->message : "unknown");
                    if (err) g_error_free(err);
                }
            }
            start_child();
        }
    }
    return G_SOURCE_CONTINUE;
}

/* ── auth-key sentinel ───────────────────────────────────────────────────── */

/* The run script drops SENTINEL_FILE after `tailscale up` used the auth key.
 * The exit-code-0 path in watchdog_cb rarely fires since the child stays up. */
static gboolean authkey_sentinel_cb(gpointer G_GNUC_UNUSED data) {
    if (access(SENTINEL_FILE, F_OK) != 0)
        return G_SOURCE_CONTINUE;

    if (g_ax_handle && cfg_auth_key && *cfg_auth_key) {
        GError *err = NULL;
        if (ax_parameter_set(g_ax_handle, "AuthKey", "", TRUE, &err)) {
            free(cfg_auth_key); cfg_auth_key = strdup("");
            syslog(LOG_INFO, "AuthKey cleared after successful auth (sentinel)");
        } else {
            syslog(LOG_WARNING, "failed to clear AuthKey: %s",
                   err ? err->message : "unknown");
            if (err) g_error_free(err);
        }
    }
    unlink(SENTINEL_FILE);
    return G_SOURCE_CONTINUE;
}

/* ── config file ─────────────────────────────────────────────────────────── */

static void load_config_cache(AXParameter *handle) {
    GError *error = NULL;
    gchar *val = NULL;

#define LOAD(name, field) \
    val = NULL; error = NULL; \
    if (ax_parameter_get(handle, name, &val, &error)) { \
        free(field); field = val ? strdup(val) : strdup(""); \
        g_free(val); val = NULL; \
    } else { \
        syslog(LOG_WARNING, "ax_parameter_get %s failed: %s", name, \
               error ? error->message : "unknown"); \
        if (error) { g_error_free(error); error = NULL; } \
    }

    LOAD("CustomServer",   cfg_custom_server)
    LOAD("AuthKey",        cfg_auth_key)
#ifdef HAS_PROXY_PORTS
    LOAD("HttpProxyPort",  cfg_http_proxy_port)
    LOAD("Socks5Port",     cfg_socks5_port)
#endif
    LOAD("AcceptDNS",      cfg_accept_dns)
    LOAD("AcceptRoutes",   cfg_accept_routes)
    LOAD("AdvertiseRoutes", cfg_advertise_routes)
    LOAD("ExitNode",       cfg_exit_node)
    LOAD("ExitNodeAllowLAN", cfg_exit_node_lan)
    LOAD("SendLogs",       cfg_send_logs)
#undef LOAD
}

/* The run script sources this file, so every value must be a single-quoted
 * shell literal or it would be executed. */
static void write_var(FILE *f, const char *name, const char *value) {
    fprintf(f, "%s='", name);
    for (const char *p = value; *p; p++) {
        if (*p == '\'')
            fputs("'\\''", f);
        else
            fputc(*p, f);
    }
    fputs("'\n", f);
}

static void write_config_file(void) {
    FILE *f = fopen_private(CONFIG_FILE, "w");
    if (!f) {
        syslog(LOG_ERR, "cannot open config file %s: %s",
               CONFIG_FILE, strerror(errno));
        return;
    }
    write_var(f, "CUSTOM_SERVER",    cache_get(&cfg_custom_server,   ""));
    write_var(f, "AUTH_KEY",         cache_get(&cfg_auth_key,        ""));
#ifdef HAS_PROXY_PORTS
    write_var(f, "CONF_HTTP",        cache_get(&cfg_http_proxy_port, "8080"));
    write_var(f, "CONF_SOCKS",       cache_get(&cfg_socks5_port,     "1080"));
#endif
    write_var(f, "ACCEPT_DNS",       cache_get(&cfg_accept_dns,      "false"));
    write_var(f, "ACCEPT_ROUTES",    cache_get(&cfg_accept_routes,   "false"));
    write_var(f, "ADVERTISE_ROUTES", cache_get(&cfg_advertise_routes, ""));
    write_var(f, "EXIT_NODE",        cache_get(&cfg_exit_node,       ""));
    write_var(f, "EXIT_NODE_ALLOW_LAN", cache_get(&cfg_exit_node_lan, "true"));
    write_var(f, "SEND_LOGS",        cache_get(&cfg_send_logs,       "true"));
    fclose(f);
#ifdef HAS_PROXY_PORTS
    syslog(LOG_INFO, "config updated: http=%s socks=%s server=%s",
           cache_get(&cfg_http_proxy_port, "8080"),
           cache_get(&cfg_socks5_port,     "1080"),
           cache_get(&cfg_custom_server,   "(default)"));
#else
    syslog(LOG_INFO, "config updated: server=%s",
           cache_get(&cfg_custom_server, "(default)"));
#endif
}

/* ── ACAP parameter callback ─────────────────────────────────────────────── */

static gboolean debounced_restart(gpointer G_GNUC_UNUSED data) {
    reload_timer_id = 0;
    if (g_ax_handle)
        load_config_cache(g_ax_handle);
    write_config_file();
    syslog(LOG_INFO, "restarting with new config");
    stop_child();
    start_child();
    return G_SOURCE_REMOVE;
}

static void parameter_changed(const gchar *name, const gchar *value,
                               gpointer G_GNUC_UNUSED handle_void_ptr) {
    const char *dot = strrchr(name, '.');
    const char *short_name = dot ? dot + 1 : name;

    syslog(LOG_INFO, "parameter changed: %s", short_name);

    if      (strcmp(short_name, "CustomServer")   == 0) cache_set(&cfg_custom_server,   value);
    else if (strcmp(short_name, "AuthKey")        == 0) cache_set(&cfg_auth_key,        value);
#ifdef HAS_PROXY_PORTS
    else if (strcmp(short_name, "HttpProxyPort")  == 0) cache_set(&cfg_http_proxy_port, value);
    else if (strcmp(short_name, "Socks5Port")     == 0) cache_set(&cfg_socks5_port,     value);
#endif
    else if (strcmp(short_name, "AcceptDNS")      == 0) cache_set(&cfg_accept_dns,      value);
    else if (strcmp(short_name, "AcceptRoutes")   == 0) cache_set(&cfg_accept_routes,   value);
    else if (strcmp(short_name, "AdvertiseRoutes") == 0) cache_set(&cfg_advertise_routes, value);
    else if (strcmp(short_name, "ExitNode")       == 0) cache_set(&cfg_exit_node,       value);
    else if (strcmp(short_name, "ExitNodeAllowLAN") == 0) cache_set(&cfg_exit_node_lan, value);
    else if (strcmp(short_name, "SendLogs")       == 0) cache_set(&cfg_send_logs,       value);

    if (reload_timer_id)
        g_source_remove(reload_timer_id);
    reload_timer_id = g_timeout_add(300, debounced_restart, NULL);
}

/* ── embedded settings HTTP server (reverse-proxy fallback) ──────────────────
 * For devices without /axis-cgi/param.cgi (e.g. recorders); reached via the
 * manifest reverseProxy at /local/Tailscale_VPN/api/settings. */

#define HTTP_PORT 2201

static const char *http_param_names[] = {
    "CustomServer", "AuthKey",
#ifdef HAS_PROXY_PORTS
    "HttpProxyPort", "Socks5Port",
#endif
    "AcceptDNS", "AcceptRoutes", "AdvertiseRoutes",
    "ExitNode", "ExitNodeAllowLAN", "SendLogs"
};

static void cache_set_by_name(const char *name, const char *value) {
    if      (strcmp(name, "CustomServer")    == 0) cache_set(&cfg_custom_server,    value);
    else if (strcmp(name, "AuthKey")         == 0) cache_set(&cfg_auth_key,         value);
#ifdef HAS_PROXY_PORTS
    else if (strcmp(name, "HttpProxyPort")   == 0) cache_set(&cfg_http_proxy_port,  value);
    else if (strcmp(name, "Socks5Port")      == 0) cache_set(&cfg_socks5_port,      value);
#endif
    else if (strcmp(name, "AcceptDNS")       == 0) cache_set(&cfg_accept_dns,       value);
    else if (strcmp(name, "AcceptRoutes")    == 0) cache_set(&cfg_accept_routes,    value);
    else if (strcmp(name, "AdvertiseRoutes") == 0) cache_set(&cfg_advertise_routes, value);
    else if (strcmp(name, "ExitNode")        == 0) cache_set(&cfg_exit_node,        value);
    else if (strcmp(name, "ExitNodeAllowLAN") == 0) cache_set(&cfg_exit_node_lan,   value);
    else if (strcmp(name, "SendLogs")        == 0) cache_set(&cfg_send_logs,        value);
}

static int http_is_known_param(const char *name) {
    for (size_t i = 0; i < G_N_ELEMENTS(http_param_names); i++)
        if (strcmp(name, http_param_names[i]) == 0) return 1;
    return 0;
}

static void http_json_append_escaped(GString *out, const char *s) {
    for (const char *p = s; *p; p++) {
        switch (*p) {
            case '"':  g_string_append(out, "\\\""); break;
            case '\\': g_string_append(out, "\\\\"); break;
            case '\n': g_string_append(out, "\\n");  break;
            case '\r': g_string_append(out, "\\r");  break;
            case '\t': g_string_append(out, "\\t");  break;
            default:
                if ((unsigned char)*p < 0x20)
                    g_string_append_printf(out, "\\u%04x", (unsigned char)*p);
                else
                    g_string_append_c(out, *p);
        }
    }
}

static gchar *http_build_settings_json(AXParameter *handle) {
    GString *out = g_string_new("{");
    for (size_t i = 0; i < G_N_ELEMENTS(http_param_names); i++) {
        gchar *val = NULL;
        GError *err = NULL;
        if (!ax_parameter_get(handle, http_param_names[i], &val, &err)) {
            if (err) g_error_free(err);
            val = g_strdup("");
        }
        if (i) g_string_append_c(out, ',');
        /* The auth key is never sent back; AuthKeySet says whether one is stored. */
        if (strcmp(http_param_names[i], "AuthKey") == 0) {
            g_string_append_printf(out, "\"AuthKey\":\"\",\"AuthKeySet\":%s",
                                   (val && *val) ? "true" : "false");
            g_free(val);
            continue;
        }
        g_string_append_printf(out, "\"%s\":\"", http_param_names[i]);
        http_json_append_escaped(out, val ? val : "");
        g_string_append_c(out, '"');
        g_free(val);
    }
    g_string_append_c(out, '}');
    /* Not g_string_free(out, FALSE): glib >= 2.76 headers turn it into
     * g_string_free_and_steal(), missing from older runtimes (AXIS OS 11.x). */
    gchar *json_result = g_strdup(out->str);
    g_string_free(out, TRUE);
    return json_result;
}

static gchar *http_url_decode(const char *s, size_t len) {
    GString *out = g_string_new(NULL);
    for (size_t i = 0; i < len; i++) {
        char c = s[i];
        if (c == '+') {
            g_string_append_c(out, ' ');
        } else if (c == '%' && i + 2 < len &&
                   g_ascii_isxdigit(s[i + 1]) && g_ascii_isxdigit(s[i + 2])) {
            int hi = g_ascii_xdigit_value(s[i + 1]);
            int lo = g_ascii_xdigit_value(s[i + 2]);
            g_string_append_c(out, (char)((hi << 4) | lo));
            i += 2;
        } else {
            g_string_append_c(out, c);
        }
    }
    gchar *decoded_result = g_strdup(out->str);
    g_string_free(out, TRUE);
    return decoded_result;
}

/* Apply an application/x-www-form-urlencoded body of shortName=value pairs to
 * the parameter store. Returns the number of parameters successfully set. */
static int http_apply_settings(AXParameter *handle, const char *body, size_t len) {
    int applied = 0;
    size_t start = 0;
    for (size_t i = 0; i <= len; i++) {
        if (i == len || body[i] == '&') {
            size_t seg_len = i - start;
            if (seg_len > 0) {
                const char *seg = body + start;
                const char *eq = memchr(seg, '=', seg_len);
                if (eq) {
                    size_t nlen = (size_t)(eq - seg);
                    gchar *name = g_strndup(seg, nlen);
                    gchar *value = http_url_decode(eq + 1, seg_len - nlen - 1);
                    gchar *clean = param_lines_clean(value);
                    if (clean) {
                        g_free(value);
                        value = clean;
                    }
                    if (http_is_known_param(name)) {
                        GError *err = NULL;
                        if (ax_parameter_set(handle, name, value, TRUE, &err)) {
                            cache_set_by_name(name, value);
                            applied++;
                        } else {
                            syslog(LOG_WARNING, "http set %s failed: %s",
                                   name, err ? err->message : "unknown");
                            if (err) g_error_free(err);
                        }
                    }
                    g_free(name);
                    g_free(value);
                }
            }
            start = i + 1;
        }
    }
    return applied;
}

static size_t http_parse_content_length(const char *hdr, size_t hlen) {
    const char *key = "content-length:";
    size_t klen = strlen(key);
    for (size_t i = 0; i + klen <= hlen; i++) {
        if (g_ascii_strncasecmp(hdr + i, key, klen) == 0) {
            i += klen;
            while (i < hlen && (hdr[i] == ' ' || hdr[i] == '\t')) i++;
            return (size_t)strtoul(hdr + i, NULL, 10);
        }
    }
    return 0;
}

/* Required on every POST. HTML forms cannot set custom headers, and a
 * cross-origin fetch that does needs a CORS preflight, which the camera's web
 * server rejects, so other sites cannot change settings with an admin's
 * session. */
#define ACTION_HEADER "X-Tailscale-Action"

static gboolean has_action_header(const char *headers, gsize length) {
    gchar *lower = g_ascii_strdown(headers, (gssize)length);
    gchar *wanted = g_ascii_strdown("\r\n" ACTION_HEADER ":", -1);
    gboolean found = strstr(lower, wanted) != NULL;
    g_free(wanted);
    g_free(lower);
    return found;
}

static void http_send(GOutputStream *out, const char *status,
                      const char *ctype, const char *body) {
    gchar *resp = g_strdup_printf(
        "HTTP/1.1 %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n"
        "\r\n"
        "%s",
        status, ctype, strlen(body), body);
    g_output_stream_write_all(out, resp, strlen(resp), NULL, NULL, NULL);
    g_free(resp);
}

static gboolean http_on_incoming(GSocketService    *service G_GNUC_UNUSED,
                                 GSocketConnection *connection,
                                 GObject           *source  G_GNUC_UNUSED,
                                 gpointer           user_data) {
    AXParameter   *handle = (AXParameter *)user_data;
    GInputStream  *in  = g_io_stream_get_input_stream(G_IO_STREAM(connection));
    GOutputStream *out = g_io_stream_get_output_stream(G_IO_STREAM(connection));

    GString *req = g_string_new(NULL);
    char buf[2048];
    int have_headers = 0;
    size_t header_end = 0;
    size_t content_length = 0;

    while (1) {
        gssize n = g_input_stream_read(in, buf, sizeof(buf), NULL, NULL);
        if (n <= 0) break;
        g_string_append_len(req, buf, n);
        if (!have_headers) {
            char *p = g_strstr_len(req->str, req->len, "\r\n\r\n");
            if (p) {
                have_headers = 1;
                header_end = (size_t)(p - req->str) + 4;
                content_length = http_parse_content_length(req->str, header_end);
            }
        }
        if (have_headers && req->len - header_end >= content_length) break;
        if (req->len > 262144) break; /* safety cap */
    }

    int is_get = 0, is_post = 0, is_settings = 0;
    if (have_headers) {
        if (g_str_has_prefix(req->str, "GET "))  is_get = 1;
        if (g_str_has_prefix(req->str, "POST ")) is_post = 1;
        const char *sp1 = strchr(req->str, ' ');
        if (sp1) {
            const char *path = sp1 + 1;
            const char *sp2 = strchr(path, ' ');
            size_t plen = sp2 ? (size_t)(sp2 - path) : strlen(path);
            const char *q = memchr(path, '?', plen);
            size_t match_len = q ? (size_t)(q - path) : plen;
            if (match_len >= 8 &&
                g_ascii_strncasecmp(path + match_len - 8, "settings", 8) == 0)
                is_settings = 1;
        }
    }

    if (is_post && !has_action_header(req->str, (gsize)header_end)) {
        syslog(LOG_WARNING, "rejected POST without %s header", ACTION_HEADER);
        http_send(out, "403 Forbidden", "application/json",
                  "{\"error\":\"missing " ACTION_HEADER " header\"}");
    } else if (is_settings && is_get) {
        gchar *json = http_build_settings_json(handle);
        http_send(out, "200 OK", "application/json", json);
        g_free(json);
    } else if (is_settings && is_post) {
        const char *body = req->str + header_end;
        size_t body_len = req->len - header_end;
        if (body_len > content_length) body_len = content_length;
        int applied = http_apply_settings(handle, body, body_len);
        syslog(LOG_INFO, "settings http: applied %d parameter(s)", applied);
        if (reload_timer_id) g_source_remove(reload_timer_id);
        reload_timer_id = g_timeout_add(300, debounced_restart, NULL);
        http_send(out, "200 OK", "text/plain", "OK");
    } else {
        http_send(out, "404 Not Found", "text/plain", "Not found");
    }

    g_string_free(req, TRUE);
    g_io_stream_close(G_IO_STREAM(connection), NULL, NULL);
    return TRUE;
}

static void http_server_start(AXParameter *handle) {
    GError *err = NULL;
    GSocketService *service = g_socket_service_new();
    GInetAddress   *addr    = g_inet_address_new_from_string("127.0.0.1");
    GSocketAddress *saddr   = g_inet_socket_address_new(addr, HTTP_PORT);

    if (!g_socket_listener_add_address(G_SOCKET_LISTENER(service), saddr,
                                       G_SOCKET_TYPE_STREAM, G_SOCKET_PROTOCOL_TCP,
                                       NULL, NULL, &err)) {
        syslog(LOG_WARNING, "settings http: bind 127.0.0.1:%d failed: %s",
               HTTP_PORT, err ? err->message : "unknown");
        if (err) g_error_free(err);
        g_object_unref(service);
    } else {
        g_signal_connect(service, "incoming", G_CALLBACK(http_on_incoming), handle);
        g_socket_service_start(service);
        syslog(LOG_INFO, "settings http server listening on 127.0.0.1:%d", HTTP_PORT);
    }
    g_object_unref(addr);
    g_object_unref(saddr);
}

/* ── signal handler ──────────────────────────────────────────────────────── */

static gboolean signal_handler(gpointer loop) {
    syslog(LOG_INFO, "stopping");
    stop_child();
    g_main_loop_quit((GMainLoop *)loop);
    return G_SOURCE_REMOVE;
}

/* ── main ────────────────────────────────────────────────────────────────── */

int main(void) {
    GError *error = NULL;

    openlog(APP_NAME, LOG_PID, LOG_USER);
    syslog(LOG_INFO, "starting");

    /* First, before a library installs GLib's signal handler: a stop that arrives
     * while the app starts (AXIS OS restarts it right after an install) waits for
     * the main loop. Added later, it was lost, and AXIS OS killed the app after 90 s. */
    GMainLoop *loop = g_main_loop_new(NULL, FALSE);
    g_unix_signal_add(SIGTERM, signal_handler, loop);
    g_unix_signal_add(SIGINT,  signal_handler, loop);

    mkdir("/usr/local/packages/Tailscale_VPN/localdata", 0755);

    /* A stale sentinel would clear a freshly configured key before use. */
    unlink(SENTINEL_FILE);

    AXParameter *handle = ax_parameter_new(APP_NAME, &error);
    if (!handle) {
        syslog(LOG_ERR, "ax_parameter_new: %s",
               error ? error->message : "unknown");
        if (error) g_error_free(error);
        return 1;
    }
    param_lines_watch(handle);
    g_ax_handle = handle;

    ensure_param(handle, "AdvertiseRoutes", "");
    ensure_param(handle, "ExitNode", "");
    ensure_param(handle, "ExitNodeAllowLAN", "true");
    ensure_param(handle, "SendLogs", "true");

    load_config_cache(handle);
    write_config_file();
    start_child();

    const char *params[] = {
        "CustomServer", "AuthKey",
#ifdef HAS_PROXY_PORTS
        "HttpProxyPort", "Socks5Port",
#endif
        "AcceptDNS", "AcceptRoutes", "AdvertiseRoutes",
        "ExitNode", "ExitNodeAllowLAN", "SendLogs"
    };
    for (size_t i = 0; i < sizeof(params) / sizeof(params[0]); i++) {
        if (!param_lines_register(handle, params[i],
                                            parameter_changed, handle, &error)) {
            syslog(LOG_WARNING, "register callback %s: %s",
                   params[i], error ? error->message : "unknown");
            if (error) { g_error_free(error); error = NULL; }
        }
    }

    http_server_start(handle);

    g_timeout_add_seconds(60, watchdog_cb, NULL);
    g_timeout_add_seconds(5, authkey_sentinel_cb, NULL);

    syslog(LOG_INFO, "running — watching for parameter changes");
    g_main_loop_run(loop);

    g_main_loop_unref(loop);
    ax_parameter_free(handle);
    return 0;
}
