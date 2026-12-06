#pragma once

#include <filesystem>
#include <optional>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
#include "Core/Layer.h"
#include "Migration/Migration.h"
#include "Events/Event.h"

struct Error
{
	std::filesystem::path filepath;
	uint32_t lineNumber;
	std::string message;

	Error(const std::filesystem::path& path, uint32_t lineNumber, const std::string& message)
		:filepath(path), lineNumber(lineNumber), message(message) {}
};

class ErrorListPanel :
	public Layer
{
public:
	explicit ErrorListPanel(bool* show);
	~ErrorListPanel() = default;

	void OnAttach() override;
	void OnUpdate(float deltaTime) override;
	void OnImGuiRender() override;

	void OnEvent(Event& event) override;

	bool AddError(Error& error);
	void ClearAllErrors();
	// One row per file the project's upgrade left as it was, until the next upgrade
	void SetUpgradeFailures(const std::vector<Migration::ProjectReport::File>& failed);
private:
	void CopyErrors(bool selectedOnly);
	// One row per missing asset path in the open scene, kept apart from script errors so Play doesn't clear them
	void FindMissingAssets();
	// A fixed row (a missing asset or a file that didn't upgrade) has no line to open
	void DrawRow(size_t row, Error& error, bool& selected, bool fixedRow);
	void ClearSelection();
	void CountSelected();
	size_t FixedRowCount() const { return m_MissingAssets.size() + m_UpgradeFailures.size(); }

private:
	bool* m_Show;

	std::vector<std::pair<Error, bool>> m_ErrorList;
	std::vector<std::pair<Error, bool>> m_MissingAssets;
	std::vector<std::pair<Error, bool>> m_UpgradeFailures;
	bool m_FindMissingAssets = false;
	uint32_t m_NumberSelected = 0;

	// Index of the most recent error, highlighted until a row is clicked
	std::optional<size_t> m_NewestError;
	double m_NewestErrorTime = 0.0;
	bool m_ScrollToNewest = false;
	bool m_FocusRequested = false;
	bool m_PauseRequested = false;
};
