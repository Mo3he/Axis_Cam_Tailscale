/* Two guards for the app's parameters: no line breaks, and no missed changes.
 *
 * Line breaks:
 * AXIS OS stores parameters in a key file. A value containing a line break
 * (from param.cgi, the app's own API or an older version) is written there as
 * is, and on the next install or upgrade the file can no longer be read: the
 * install fails with error 10 and AXIS OS removes the app, keeping the bad
 * settings, so every later install fails too.
 *
 * Missed changes: axparameter gets its D-Bus name in the background, once the
 * main loop runs. A change made after the app read its parameters and before
 * that moment is never reported, and the app would work with the old value
 * until it restarts. */
#ifndef PARAM_LINES_H
#define PARAM_LINES_H

#include <axsdk/axparameter.h>
#include <glib.h>

/* Returns value without line breaks (those at the ends removed, a run inside
 * replaced by a comma), or NULL when it has none. Free with g_free. */
gchar *param_lines_clean(const gchar *value);

/* Rewrites every parameter of the app that contains a line break, now and
 * every 30 s, and notes the values for param_lines_register. Call it right
 * after ax_parameter_new, before the app reads its parameters, from the main
 * loop thread, never from a parameter callback (axparameter calls there can
 * deadlock). */
void param_lines_watch(AXParameter *handle);

/* Use instead of ax_parameter_register_callback. Also compares the parameter
 * with its value at param_lines_watch once, 5 s after the main loop started,
 * and calls callback for a change that was not reported. */
gboolean param_lines_register(AXParameter *handle, const gchar *name, AXParameterCallback *callback,
                              gpointer user_data, GError **error);

/* Checks every parameter once; call after the app saved settings itself.
 * Returns the number of values rewritten. */
guint param_lines_repair(AXParameter *handle);

#endif
