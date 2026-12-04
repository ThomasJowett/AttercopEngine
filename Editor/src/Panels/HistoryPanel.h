#pragma once

#include "Core/Layer.h"
#include "Core/core.h"

#include <cstddef>

class SceneHistory;

// The scene's undo steps, oldest first; clicking one undoes or redoes to it
class HistoryPanel
	: public Layer
{
public:
	HistoryPanel(bool* show, Ref<SceneHistory> history);
	~HistoryPanel() = default;

	void OnImGuiRender() override;

private:
	bool* m_Show;
	Ref<SceneHistory> m_History;

	// Scrolls to the current row when the position or step count changes
	size_t m_LastPosition = 0;
	size_t m_LastStepCount = 0;
};
