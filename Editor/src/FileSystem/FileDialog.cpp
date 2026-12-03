#include "FileDialog.h"

#include "Utilities/StringUtils.h"
#include "Logging/Logger.h"

#include <filesystem>

#ifdef _WINDOWS
#include <commdlg.h>
#include <cderr.h>

void LogError(DWORD errorCode)
{
	switch (errorCode)
	{
	case CDERR_DIALOGFAILURE:
		ENGINE_ERROR("Failed to create the dialog box.");
		break;
	case CDERR_FINDRESFAILURE:
		ENGINE_ERROR("Failed to find the specified resource.");
		break;
	case CDERR_INITIALIZATION:
		ENGINE_ERROR("Failed to initialize the dialog box.");
		break;
	case CDERR_LOADRESFAILURE:
		ENGINE_ERROR("Failed to load the specified resource.");
		break;
	case CDERR_LOADSTRFAILURE:
		ENGINE_ERROR("Failed to load the specified string.");
		break;
	case CDERR_LOCKRESFAILURE:
		ENGINE_ERROR("Failed to lock the specified resource.");
		break;
	case CDERR_MEMALLOCFAILURE:
		ENGINE_ERROR("Failed to allocate memory for the dialog box.");
		break;
	case CDERR_MEMLOCKFAILURE:
		ENGINE_ERROR("Failed to lock memory for the dialog box.");
		break;
	case CDERR_NOHINSTANCE:
		ENGINE_ERROR("Failed to find the application instance handle.");
		break;
	case CDERR_NOHOOK:
		ENGINE_ERROR("Failed to install a hook procedure.");
		break;
	case CDERR_NOTEMPLATE:
		ENGINE_ERROR("Failed to find the specified template.");
		break;
	case CDERR_STRUCTSIZE:
		ENGINE_ERROR("Invalid structure size.");
		break;
	case FNERR_BUFFERTOOSMALL:
		ENGINE_ERROR("The buffer is too small to hold the selected file name.");
		break;
	case FNERR_INVALIDFILENAME:
		ENGINE_ERROR("The selected file name is invalid.");
		break;
	case FNERR_SUBCLASSFAILURE:
		ENGINE_ERROR("Failed to subclass the list box.");
		break;
	default:
		ENGINE_INFO("File open cancelled.");
	}
}

static std::wstring BuildFilterString(const std::vector<DialogFilterItem>& filters)
{
	std::wstring result;
	for (const auto& filter : filters)
	{
		result += filter.Name;
		result.push_back(L'\0');
		result += filter.Spec;
		result.push_back(L'\0');
	}
	result.push_back(L'\0');
	return result;
}

std::optional<std::wstring> FileDialog::Open(const wchar_t *title, const std::vector<DialogFilterItem>& filters)
{
	wchar_t filename[MAX_PATH];
	std::wstring filterStr = BuildFilterString(filters);

	OPENFILENAME ofn;
	ZeroMemory(&filename, sizeof(filename));
	ZeroMemory(&ofn, sizeof(ofn));
	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = GetActiveWindow();
	ofn.lpstrFilter = filterStr.c_str();
	ofn.lpstrFile = filename;
	ofn.nMaxFile = MAX_PATH;
	ofn.lpstrTitle = title;
	ofn.nFilterIndex = 1;
	ofn.Flags = OFN_DONTADDTORECENT | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

	if (!GetOpenFileName(&ofn))
	{
		LogError(CommDlgExtendedError());

		return std::nullopt;
	}

	return std::wstring(filename);
}

std::optional<std::vector<std::wstring>> FileDialog::MultiOpen(const wchar_t *title, const std::vector<DialogFilterItem>& filters)
{
	// Room for the folder and every selected name
	std::vector<wchar_t> filename(32768, L'\0');
	std::wstring filterStr = BuildFilterString(filters);

	OPENFILENAME ofn;
	ZeroMemory(&ofn, sizeof(ofn));
	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = GetActiveWindow();
	ofn.lpstrFilter = filterStr.c_str();
	ofn.lpstrFile = filename.data();
	ofn.nMaxFile = static_cast<DWORD>(filename.size());
	ofn.lpstrTitle = title;
	ofn.Flags = OFN_DONTADDTORECENT | OFN_FILEMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

	if (!GetOpenFileName(&ofn))
	{
		LogError(CommDlgExtendedError());

		return std::nullopt;
	}

	std::vector<std::wstring> files;

	// One file comes back as a full path; several as the folder then each name, all null-separated
	wchar_t *str = ofn.lpstrFile;
	std::wstring directory = str;
	str += (directory.length() + 1);
	if (!*str)
	{
		files.push_back(directory);
		return files;
	}
	while (*str)
	{
		std::wstring file = str;
		str += (file.length() + 1);
		files.push_back((std::filesystem::path(directory) / file).wstring());
	}

	return files;
}

std::optional<std::wstring> FileDialog::SaveAs(const wchar_t *title, const std::vector<DialogFilterItem>& filters)
{
	wchar_t filename[MAX_PATH];
	std::wstring filterStr = BuildFilterString(filters);

	OPENFILENAME ofn;
	ZeroMemory(&filename, sizeof(filename));
	ZeroMemory(&ofn, sizeof(ofn));
	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = GetActiveWindow();
	ofn.lpstrFilter = filterStr.c_str();
	ofn.lpstrFile = filename;
	ofn.nMaxFile = MAX_PATH;
	ofn.lpstrTitle = title;
	ofn.Flags = OFN_DONTADDTORECENT | OFN_FILEMUSTEXIST;

	if (!GetSaveFileName(&ofn))
	{
		LogError(CommDlgExtendedError());

		return std::nullopt;
	}

	return std::wstring(filename);
}

#elif defined(__linux__)

#include <linux/limits.h>

// Decodes UTF-8 into UTF-32 wchar_t
static std::wstring Utf8ToWide(const std::string& utf8)
{
	std::wstring result;
	for (size_t i = 0; i < utf8.size();)
	{
		unsigned char lead = (unsigned char)utf8[i];
		size_t length = lead < 0x80 ? 1 : (lead >> 5) == 0x6 ? 2 : (lead >> 4) == 0xE ? 3 : 4;
		wchar_t codePoint = length == 1 ? lead : length == 2 ? (lead & 0x1F) : length == 3 ? (lead & 0x0F) : (lead & 0x07);
		for (size_t j = 1; j < length && i + j < utf8.size(); ++j)
			codePoint = (codePoint << 6) | (utf8[i + j] & 0x3F);
		result += codePoint;
		i += length;
	}
	return result;
}

static std::wstring BuildZenityFilter(const std::vector<DialogFilterItem>& filters)
{
	std::wstring result;
	for (const auto& filter : filters)
	{
		result += L"--file-filter=\"";
		result += filter.Name;
		result += L" | ";
		result += filter.Spec;
		result += L"\" ";
	}
	return result;
}

std::optional<std::wstring> FileDialog::Open(const wchar_t *title, const std::vector<DialogFilterItem>& filters)
{
	char call[2048];
	std::string outputString;
	std::wstring filterStr = BuildZenityFilter(filters);

	if (!filters.empty())
		sprintf(call, "zenity --file-selection --modal --title=\"%ls\" %ls 2>&1", title, filterStr.c_str());
	else
		sprintf(call, "zenity --file-selection --modal --title=\"%ls\"  2>&1", title);

	FILE *f = popen(call, "r");

	if (f)
	{
		char outpLine[PATH_MAX];
		while (!feof(f))
		{
			if(fgets(outpLine, PATH_MAX, f) != NULL)
			{
				outputString += outpLine;

				rtrim(outputString);
			}
		}

		ENGINE_DEBUG(outputString);

		pclose(f);

		if(!outputString.empty())
			return Utf8ToWide(outputString);
	}
	return std::nullopt;
}

std::optional<std::vector<std::wstring>> FileDialog::MultiOpen(const wchar_t *title, const std::vector<DialogFilterItem>& filters)
{
	char call[2048];
	std::string outputString;
	std::wstring filterStr = BuildZenityFilter(filters);

	// Paths only, separated by '|'
	if (!filters.empty())
		sprintf(call, "zenity --file-selection --modal --title=\"%ls\" %ls --multiple --separator='|' 2>/dev/null", title, filterStr.c_str());
	else
		sprintf(call, "zenity --file-selection --modal --title=\"%ls\" --multiple --separator='|' 2>/dev/null", title);

	FILE *f = popen(call, "r");

	if(f)
	{
		char outpLine[PATH_MAX];
		while (fgets(outpLine, PATH_MAX, f) != NULL)
			outputString += outpLine;

		pclose(f);
		rtrim(outputString);

		std::vector<std::wstring> files;
		for (const std::string& path : SplitString(outputString, '|'))
		{
			if (!path.empty())
				files.push_back(std::filesystem::u8path(path).wstring());
		}

		if(!files.empty())
			return files;
	}
	return std::nullopt;
}

std::optional<std::wstring> FileDialog::SaveAs(const wchar_t *title, const std::vector<DialogFilterItem>& filters)
{
	char call[2048];
	std::string outputString;
	std::wstring filterStr = BuildZenityFilter(filters);

	if (!filters.empty())
		sprintf(call, "zenity --file-selection --modal --title=\"%ls\" %ls --save", title, filterStr.c_str());
	else
		sprintf(call, "zenity --file-selection --modal --title=\"%ls\" --save", title);

	FILE *f = popen(call, "r");

	if (f)
	{
		char outpLine[PATH_MAX];
		while (!feof(f))
		{
			if(fgets(outpLine, PATH_MAX, f) != NULL)
			{
				outputString += outpLine;

				rtrim(outputString);
			}
		}

		pclose(f);

		if(!outputString.empty())
			return Utf8ToWide(outputString);
	}

	return std::nullopt;
}

#elif defined(__EMSCRIPTEN__)
#include <emscripten.h>
#include <filesystem>

EM_ASYNC_JS(char*, TriggerWebFileDialog, (), {
	try
	{
		const [fileHandle] = await window.showOpenFilePicker();
		const file = await fileHandle.getFile();

		const arrayBuffer = await file.arrayBuffer();
		const uint8View = new Uint8Array(arrayBuffer);

		try
		{
			FS.mkdir("/project");
		}
		catch (e)
		{
		}

		const virtualPath = "project/" + file.name;
		FS.writeFile(virtualPath, uint8View);

		const byteCount = (new TextEncoder().encode(virtualPath)).length + 1;
		const pointer = _malloc(byteCount);
		stringToUTF8(virtualPath, pointer, byteCount);
		return pointer;
	}
	catch (err)
	{
		if (err.name === 'AbortError') return 0;
		console.error("File dialog error: ", err);
		return 0;
	}
});

EM_ASYNC_JS(char*, TriggerWebMultiFileDialog, (), {
	try {
		const files = await window.showOpenFilePicker({multiple: true});
		if (!files.length) return 0;
		
		try {FS.mkdir("/project"); } catch (e) {}

		const paths = [];
		for (const fileHandle of files) {
			const file = await fileHandle.getFile();
			const arrayBuffer = await file.arrayBuffer();
			const uint8View = new Uint8Array(arrayBuffer);
			const virtualPath = "project/" + file.name;
			FS.writeFile(virtualPath, uint8View);
			paths.push(virtualPath);
		}

		const result = paths.join("|");
		const byteCount = (new TextEncoder().encode(result)).length + 1;
		const pointer = _malloc(byteCount);
		stringToUTF8(result, pointer, byteCount);
		return pointer;
	} catch (err) {
		if (err.name === 'AbortError') return 0;
		console.error("File dialog error: ", err);
		return 0;
	}
});

// Resources/Web/editor_pre.js maps the chosen file to a path inside the open project, or to one that's copied out on sync
EM_ASYNC_JS(char*, TriggerWebSaveFileDialog, (const char* extension), {
	const path = await AttercopWeb.chooseSavePath(UTF8ToString(extension));
	return path ? AttercopWeb.toC(path) : 0;
});

std::optional<std::wstring> FileDialog::Open(const wchar_t *title, const std::vector<DialogFilterItem>& filters)
{
	char* virtualPathPtr = TriggerWebFileDialog();
	if (virtualPathPtr)
	{
		std::string virtualPath(virtualPathPtr);
		free(virtualPathPtr);
		return std::filesystem::u8path(virtualPath).wstring();
	}
	return std::nullopt;
}

std::optional<std::vector<std::wstring>> FileDialog::MultiOpen(const wchar_t *title, const std::vector<DialogFilterItem>& filters)
{
	char* virtualPathsPtr = TriggerWebMultiFileDialog();
	if (virtualPathsPtr)
	{
		std::string virtualPaths(virtualPathsPtr);
		free(virtualPathsPtr);
		
		std::vector<std::string> pathList = SplitString(virtualPaths, '|');
		std::vector<std::wstring> results;
		for (const std::string& path : pathList)
		{
			results.push_back(std::filesystem::u8path(path).wstring());
		}
		return results;
	}
	return std::nullopt;
}

std::optional<std::wstring> FileDialog::SaveAs(const wchar_t *title, const std::vector<DialogFilterItem>& filters)
{
	// "*.material" -> ".material"
	std::string extension;
	if (!filters.empty())
	{
		std::string spec = std::filesystem::path(filters.front().Spec).u8string();
		size_t dot = spec.find('.');
		if (dot != std::string::npos && spec.find('*', dot) == std::string::npos)
			extension = spec.substr(dot, spec.find(';', dot) - dot);
	}

	char* virtualPathPtr = TriggerWebSaveFileDialog(extension.c_str());
	if (virtualPathPtr)
	{
		std::string virtualPath(virtualPathPtr);
		free(virtualPathPtr);
		return std::filesystem::u8path(virtualPath).wstring();
	}
	return std::nullopt;
}

#elif !defined(__APPLE__)

std::optional<std::wstring> FileDialog::Open(const wchar_t *title, const std::vector<DialogFilterItem>& filters)
{
	return std::nullopt;
}
std::optional<std::vector<std::wstring>> FileDialog::MultiOpen(const wchar_t *title, const std::vector<DialogFilterItem>& filters)
{
	return std::nullopt;
}

std::optional<std::wstring> FileDialog::SaveAs(const wchar_t *title, const std::vector<DialogFilterItem>& filters)
{
	return std::nullopt;
}

#endif