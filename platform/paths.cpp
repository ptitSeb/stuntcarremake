#include "dxstdafx.h"

#include <unistd.h>

#include "platform/paths.h"

void PlatformUseDataFolder()
{
#ifdef __APPLE__
	// in an app bundle, the base path is Contents/Resources
#ifdef USE_SDL3
	const char *basePath = SDL_GetBasePath();	// SDL 3 keeps this string; don't free it
	if(basePath) {
		chdir(basePath);
		printf("chdir(\"%s\")\n", basePath);
	}
#else
	char *basePath = SDL_GetBasePath();
	if(basePath) {
		chdir(basePath);
		printf("chdir(\"%s\")\n", basePath);
		SDL_free(basePath);
	}
#endif
#else
	// this is linux only, will not work on BSD
	char buf[500];
	ssize_t bufsized = readlink("/proc/self/exe", buf, sizeof(buf)-1);
	if(bufsized>0) {
		buf[bufsized] = 0;	// readlink() doesn't terminate the string
		char* p = strrchr(buf, '/');
		if(*p) {
			*p=0;
			chdir(buf);
			printf("chdir(\"%s\")\n", buf);
		}
	}
#endif
}
