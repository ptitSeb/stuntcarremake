#ifndef	_SETTINGS_H
#define	_SETTINGS_H

// Settings that are kept in a file between games. The file is plain text, with lines of "name = number".
// A missing or wrong value means the normal one, and names that this version doesn't know are left alone.
//
// macOS:	~/Library/Application Support/StuntCarRacer/settings.txt
// Windows:	%APPDATA%\StuntCarRacer\settings.txt
// Linux:	$XDG_CONFIG_HOME/stuntcarracer/settings.txt, or ~/.config/stuntcarracer/settings.txt
// Web:		no file, so the settings last until the page is closed

typedef enum
	{
	SETTING_SMOOTH = 0,		// smooth drawing, 0 or 1
	SETTING_WRECK,			// damage can wreck the car, 0 or 1
	SETTING_CRANE,			// 0 or 1
	SETTING_SCENERY,		// 1 to 5
	SETTING_VOLUME,			// 0 to 10
	SETTING_TRACK,			// the last track, 1 to 8
	SETTING_SUPER_LEAGUE,	// the last league, 0 or 1
	SETTING_SOUNDS,			// 0 classic, 1 hi-res
	SETTING_RENDERER,		// 0 classic, 1 hi-res picture (a restart is needed to use it)
	SETTING_MODELS,			// the hi-res picture's detailed models, 0 or 1
	NUM_SETTINGS
	} SettingType;

extern void LoadSettings (void);
extern long GetSetting (SettingType setting);
extern void SetSetting (SettingType setting, long value);	// also saves it
extern long GetSettingMinimum (SettingType setting);
extern long GetSettingMaximum (SettingType setting);

#endif	/* _SETTINGS_H */
