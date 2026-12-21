#ifndef WELD_AUTOSTART_H
#define WELD_AUTOSTART_H

/* Autostart = HKCU\Software\Microsoft\Windows\CurrentVersion\Run\weld
 * pointing at the current exe path.  User-level, no admin required. */
int autostart_is_enabled(void);
int autostart_enable(void);
int autostart_disable(void);

#endif
