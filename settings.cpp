/*	============ */
/*	Include files */
/*	============ */
#include "dxstdafx.h"

#include <string>
#include "settings.h"

#ifdef linux
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

static struct
	{
	const char *name;
	long minimum, maximum;
	long value;				// starts as the normal value
	} Settings[NUM_SETTINGS] = {
	{"smooth",			0, 1,	0},
	{"wreck",			0, 1,	0},
	{"crane",			0, 1,	0},
	{"scenery",			1, 5,	5},
	{"volume",			0, 10,	10},
	{"track",			1, 8,	1},
	{"super_league",	0, 1,	0},
	{"hires_sounds",	0, 1,	0},
	{"renderer",		0, 1,	0},
	{"hires_models",	0, 1,	1}
};

#define	MAX_FILE_SIZE	(65536)		// anything longer isn't ours

/*	======================================================================================= */
/*	Function:		GetSettingsFileName, OpenSettingsFile, and so on					*/
/*																							*/
/*	Description:	What differs between the systems										*/
/*	======================================================================================= */

#ifdef linux
typedef std::string FILENAME;
#define	FILE_TEXT(text)	text

static bool GetSettingsFileName (FILENAME *name)
	{
#ifdef __EMSCRIPTEN__
	return false;
#else
	const char *home = getenv( "HOME" );
#ifdef __APPLE__
	if (!home || !*home) return false;
	*name = FILENAME(home) + "/Library/Application Support/StuntCarRacer/settings.txt";
#else
	const char *config = getenv( "XDG_CONFIG_HOME" );
	if (config && (*config == '/'))		// anything else must be ignored
		*name = config;
	else if (home && *home)
		*name = FILENAME(home) + "/.config";
	else
		return false;
	*name += "/stuntcarracer/settings.txt";
#endif
	return true;
#endif
	}

static FILE *OpenSettingsFile (const FILENAME &name, const char *mode)
	{
	return fopen( name.c_str(), mode );
	}

static bool FileExists (const FILENAME &name)
	{
	return (access( name.c_str(), F_OK ) == 0) || (errno != ENOENT);
	}

static bool ReplaceSettingsFile (const FILENAME &from, const FILENAME &to)
	{
	// rename doesn't look at whether the file is read-only
	if (FileExists( to ) && (access( to.c_str(), W_OK ) != 0))
		return false;
	return rename( from.c_str(), to.c_str() ) == 0;
	}

static void RemoveSettingsFile (const FILENAME &name)
	{
	remove( name.c_str() );
	}

static void MakeFolders (const FILENAME &name)
	{
	for (size_t i = name.find( '/', 1 ); i != FILENAME::npos; i = name.find( '/', i + 1 ))
		mkdir( name.substr( 0, i ).c_str(), 0700 );
	}
#else
typedef std::wstring FILENAME;
#define	FILE_TEXT(text)	L##text

static bool GetSettingsFileName (FILENAME *name)
	{
	WCHAR folder[MAX_PATH];
	DWORD length = GetEnvironmentVariableW( L"APPDATA", folder, MAX_PATH );
	if ((length == 0) || (length >= MAX_PATH))
		return false;
	*name = FILENAME(folder) + L"\\StuntCarRacer\\settings.txt";
	return true;
	}

static FILE *OpenSettingsFile (const FILENAME &name, const char *mode)
	{
	FILE *file;
	return (_wfopen_s( &file, name.c_str(), (*mode == 'r') ? L"rb" : L"wb" ) == 0) ? file : NULL;
	}

static bool FileExists (const FILENAME &name)
	{
	return GetFileAttributesW( name.c_str() ) != INVALID_FILE_ATTRIBUTES;
	}

static bool ReplaceSettingsFile (const FILENAME &from, const FILENAME &to)
	{
	return MoveFileExW( from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING ) != 0;
	}

static void RemoveSettingsFile (const FILENAME &name)
	{
	DeleteFileW( name.c_str() );
	}

static void MakeFolders (const FILENAME &name)
	{
	CreateDirectoryW( name.substr( 0, name.rfind( L'\\' ) ).c_str(), NULL );
	}
#endif

/*	======================================================================================= */
/*	Function:		ReadText																*/
/*																							*/
/*	Description:	Read the whole file. Returns false if there is one that can't be read,	*/
/*					so that it is not replaced												*/
/*	======================================================================================= */

static bool ReadText (const FILENAME &name, std::string *text)
	{
	char buffer[1024];
	size_t length;

	text->clear();
	FILE *file = OpenSettingsFile( name, "rb" );
	if (!file)
		return !FileExists( name );

	while (((length = fread( buffer, 1, sizeof(buffer), file )) > 0) && (text->size() <= MAX_FILE_SIZE))
		text->append( buffer, length );

	const bool good = !ferror( file ) && (text->size() <= MAX_FILE_SIZE);
	fclose( file );
	if (!good) text->clear();
	return good;
	}

/*	======================================================================================= */
/*	Function:		FindValue																*/
/*																							*/
/*	Description:	Find the line for a name. The value is text[*start] to text[*end - 1]	*/
/*	======================================================================================= */

static bool FindValue (const std::string &text, const char *name, size_t *start, size_t *end)
	{
	const char *blanks = " \t\r";
	const size_t length = strlen( name );

	for (size_t line = 0; line < text.size(); line = *end + 1)
		{
		*end = text.find( '\n', line );
		if (*end == std::string::npos) *end = text.size();

		size_t i = text.find_first_not_of( blanks, line );
		if ((i == std::string::npos) || (text.compare( i, length, name ) != 0))
			continue;
		i = text.find_first_not_of( blanks, i + length );
		if ((i == std::string::npos) || (i >= *end) || (text[i] != '='))
			continue;		// another name, or no value

		*start = i + 1;
		return true;
		}
	return false;
	}

/*	======================================================================================= */
/*	Function:		LoadSettings, GetSetting, SetSetting									*/
/*																							*/
/*	Description:	Read all the settings when the game starts, and save each change		*/
/*	======================================================================================= */

void LoadSettings (void)
	{
	FILENAME name;
	std::string text;

	if (!GetSettingsFileName( &name ) || !ReadText( name, &text ))
		return;

	for (long i = 0; i < NUM_SETTINGS; i++)
		{
		size_t start, end;
		char *rest;
		if (!FindValue( text, Settings[i].name, &start, &end ))
			continue;

		const std::string value = text.substr( start, end - start );
		const long number = strtol( value.c_str(), &rest, 10 );
		if ((rest != value.c_str()) && (value.find_first_not_of( " \t\r", rest - value.c_str() ) == std::string::npos) &&
			(number >= Settings[i].minimum) && (number <= Settings[i].maximum))
			Settings[i].value = number;
		}
	}

long GetSetting (SettingType setting)			{ return Settings[setting].value; }
long GetSettingMinimum (SettingType setting)	{ return Settings[setting].minimum; }
long GetSettingMaximum (SettingType setting)	{ return Settings[setting].maximum; }

// Only this setting's line is changed, in the file as it is now: another copy of the game may have saved others
static bool SaveSetting (const FILENAME &name, SettingType setting)
	{
	std::string text;
	char number[20];
	size_t start, end;

	if (!ReadText( name, &text ))
		return false;

	snprintf( number, sizeof(number), " %ld", Settings[setting].value );
	if (text.empty())
		text = "# Stunt Car Racer settings\n";
	if (FindValue( text, Settings[setting].name, &start, &end ))
		text.replace( start, end - start, number );
	else
		{
		if (text[text.size() - 1] != '\n') text += '\n';
		text = text + Settings[setting].name + " =" + number + "\n";
		}

	// Write another file first, so that a full disk doesn't lose the old one
	const FILENAME temporary = name + FILE_TEXT(".new");
	MakeFolders( name );
	FILE *file = OpenSettingsFile( temporary, "wb" );
	if (!file)
		return false;

	bool good = (fwrite( text.data(), 1, text.size(), file ) == text.size());
	if (fclose( file ) != 0) good = false;
	if (good) good = ReplaceSettingsFile( temporary, name );
	if (!good) RemoveSettingsFile( temporary );
	return good;
	}

void SetSetting (SettingType setting, long value)
	{
	FILENAME name;

	if (value < Settings[setting].minimum) value = Settings[setting].minimum;
	if (value > Settings[setting].maximum) value = Settings[setting].maximum;
	if (value == Settings[setting].value)
		return;

	Settings[setting].value = value;
	if (GetSettingsFileName( &name ) && !SaveSetting( name, setting ))
		printf( "Could not save the settings\n" );
	}
