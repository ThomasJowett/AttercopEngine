#pragma once

#include <string>
#include <vector>

#ifdef DEBUG
#define MAX_ASSET_VIEWERS 0
#else
#define MAX_ASSET_VIEWERS 10
#endif

#include <map>
#include <filesystem>
#include <optional>

#include "Core/Layer.h"

enum class FileType
{
	UNKNOWN,
	TEXT,
	IMAGE,
	MESH,
	SCENE,
	SCRIPT,
	AUDIO,
	MATERIAL,
	TILESET,
	SPRITESHEET,
	PHYSICSMATERIAL,
	FONT,
	BEHAVIOURTREE,
	STATEMACHINE
};

class View : public Layer
{
public:
	View(const std::string& name, const std::filesystem::path& filepath);
	virtual ~View() = default;
	const std::string& GetWindowName() const { return m_WindowName; }
	const std::filesystem::path& GetFilepath() const { return m_Filepath; }
	const std::string& GetWindowId() const { return m_WindowId; }

	// Follows the viewer's file to newPath: the path and the window title
	virtual void OnFileRenamed(const std::filesystem::path& newPath);
	// Repoints paths to other files that the viewer keeps itself; both paths are project-relative
	virtual void OnReferenceRenamed(const std::filesystem::path& oldPath, const std::filesystem::path& newPath);
protected:
	// The title is the icon and file name, followed by an ImGui ID that stays the same when the file is renamed
	void SetWindowName(const char* icon);
	// The title of a window the viewer opens, such as its save prompt, with an ID of its own
	std::string GetPopupName(const char* label) const;
	// Moves the viewer to newPath, a Save As dialog's path: its path, title and place in the open viewers. False, with
	// nothing changed, if another viewer has that file open
	bool FollowSaveAs(const std::filesystem::path& newPath);

	std::filesystem::path m_Filepath;
	std::string m_WindowName;
private:
	std::string GetDisplayTitle() const;

	std::string m_Icon;
	std::string m_WindowId;
};

class ViewerManager
{
public:

	static void OpenViewer(const std::filesystem::path& assetPath);
	// Opens a text file with the cursor on the given line, starting at 1, marked as an error if there's a message
	static void OpenViewer(const std::filesystem::path& assetPath, int line, const std::string& errorMessage = {});
	static void CloseViewer(const std::filesystem::path& assetPath);
	static void CloseAll();

	// Moves viewers of oldPath, or of files inside it when it's a folder, to the new path; both paths are project-relative
	static void OnAssetRenamed(const std::filesystem::path& oldPath, const std::filesystem::path& newPath);
	// Moves the viewer open at oldPath to newPath, for a file saved somewhere else; false if another viewer has newPath open
	static bool MoveViewer(const std::filesystem::path& oldPath, const std::filesystem::path& newPath);

	// The text of an open script with unsaved edits, so searches can match what's on screen
	static std::optional<std::string> GetUnsavedText(const std::filesystem::path& assetPath);

	static FileType GetFileType(const std::filesystem::path& assetPath);
	static const char* GetIcon(FileType fileType);
	static const char* GetTypeName(FileType fileType);

	static std::vector<std::string> GetExtensions(FileType fileType);
	static std::vector<std::string> GetAllExtensions();

	static void SaveAll();
};

