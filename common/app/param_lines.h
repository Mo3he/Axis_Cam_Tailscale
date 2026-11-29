/* Keeps line breaks out of the app's parameters.
 *
 * AXIS OS stores parameters in a key file. A value containing a line break
 * (from param.cgi, the app's own API or an older version) is written there as
 * is, and on the next install or upgrade the file can no longer be read: the
 * install fails with error 10 and AXIS OS removes the app, keeping the bad
 * settings, so every later install fails too. */
#ifndef PARAM_LINES_H
#define PARAM_LINES_H

#include <axsdk/axparameter.h>
#include <glib.h>

/* Returns value without line breaks (those at the ends removed, a run inside
 * replaced by a comma), or NULL when it has none. Free with g_free. */
gchar *param_lines_clean(const gchar *value);

/* Rewrites every parameter of the app that contains a line break, now and
 * every 30 s. Call from the main loop thread, never from a parameter
 * callback (axparameter calls there can deadlock). */
void param_lines_watch(AXParameter *handle);

/* Checks every parameter once; call after the app saved settings itself.
 * Returns the number of values rewritten. */
guint param_lines_repair(AXParameter *handle);

#endif
