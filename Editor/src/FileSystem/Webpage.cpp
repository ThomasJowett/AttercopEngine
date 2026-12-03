#include "Webpage.h"

#include "Logging/Logger.h"

#ifdef _WINDOWS
#include <Windows.h>	
#include <shellapi.h>
void Webpage::OpenWebpage(const std::wstring& url)
{
	ShellExecute(0, 0, url.c_str(), 0, 0, SW_SHOW);
}
#elif defined(__linux__) || defined(__APPLE__)
#include <cstdlib>
void Webpage::OpenWebpage(const std::wstring& url)
{
#ifdef __APPLE__
	const char* opener = "open ";
#else
	const char* opener = "xdg-open ";
#endif
	std::string urlString(url.begin(), url.end());
	std::string command = opener + urlString;

	int result = std::system(command.c_str());
	if (result != 0)
		CLIENT_ERROR("Failed to open webpage {0} (exit code {1})", urlString, result);
}
#elif defined(__EMSCRIPTEN__)
#include <emscripten.h>
void Webpage::OpenWebpage(const std::wstring& url)
{
	std::string urlString(url.begin(), url.end());
	emscripten_run_script(("window.open('" + urlString + "', '_blank');").c_str());
}
#endif