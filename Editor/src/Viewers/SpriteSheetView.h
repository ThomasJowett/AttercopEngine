#pragma once

#include "ViewerManager.h"
#include "Asset/SpriteSheet.h"
#include "Interfaces/ISaveable.h"
#include "Interfaces/IUndoable.h"
#include "History/SnapshotHistory.h"
#include "Scene/Components/AnimatedSpriteComponent.h"
#include "Animation/Animation.h"
#include "Core/core.h"

#include <string>
#include <utility>
#include <vector>
#include <cstdint>
#include <filesystem>

class SpriteSheetView final :
	public View, public ISaveable, public IUndoable
{
public:
	SpriteSheetView(bool* show, std::filesystem::path filepath);
	~SpriteSheetView() final = default;

	virtual void OnAttach() override;
	virtual void OnUpdate(float deltaTime) override;
	virtual void OnImGuiRender() override;
	virtual void OnFileRenamed(const std::filesystem::path& newPath) override;
	virtual void OnReferenceRenamed(const std::filesystem::path& oldPath, const std::filesystem::path& newPath) override;
	// Inherited via ISaveable
	virtual void Save() override;
	virtual void SaveAs() override;
	virtual bool NeedsSaving() override { return m_History.IsDirty(); }
	// Inherited via IUndoable
	virtual void Undo(int asteps) override;
	virtual void Redo(int asteps) override;
	virtual bool CanUndo() const override;
	virtual bool CanRedo() const override;
private:
	// The local sprite sheet's saved form, and the animation renames Save passes on to the scene
	struct State
	{
		std::string saved;
		std::vector<std::pair<std::string, std::string>> animationRenames;

		bool operator==(const State& other) const { return saved == other.saved; }
	};

	State CaptureState() const;
	void ApplyState(const State& state);
	// Puts back what's saved, with a new history
	void DiscardEdits();
	// Commits the open edit once no item is active
	void CloseEdit(bool force = false);

	static bool CompareName(std::pair<std::string,Animation*>& first, std::pair<std::string, Animation*>& second);
	static bool CompareStartFrame(std::pair<std::string,Animation*>& first, std::pair<std::string, Animation*>& second);
	static bool CompareFrameCount(std::pair<std::string, Animation*>& first, std::pair<std::string, Animation*>& second);
	static bool CompareHoldTime(std::pair<std::string, Animation*>& first, std::pair<std::string, Animation*>& second);
	static bool CompareNameReverse(std::pair<std::string,Animation*>& first, std::pair<std::string, Animation*>& second);
	static bool CompareStartFrameReverse(std::pair<std::string,Animation*>& first, std::pair<std::string, Animation*>& second);
	static bool CompareFrameCountReverse(std::pair<std::string, Animation*>& first, std::pair<std::string, Animation*>& second);
	static bool CompareHoldTimeReverse(std::pair<std::string, Animation*>& first, std::pair<std::string, Animation*>& second);

	void GetListOfAnimations();
	void DrawEventStrip(Animation& animation);
	bool* m_Show;

	Ref<SpriteSheet> m_SpriteSheet;
	Ref<SpriteSheet> m_LocalSpriteSheet;
	AnimatedSpriteComponent m_PreviewSprite;

	DocumentHistory<State> m_History;

	float m_Zoom = 1.0f;

	std::vector<std::vector<bool>> m_SelectedFrames;
	int m_SelectedAnimation = 0;
    int m_ActiveIndex = -1; // Used for determining if the input buffer is active
	std::vector<std::pair<std::string, Animation*>> m_AnimationsSorted;

	char m_InputBuffer[1024] = "";

	// Event name being edited in the frame strip
	const Animation* m_EditingEventAnimation = nullptr;
	uint32_t m_EditingEventFrame = 0;
	std::string m_EditingEventName;
	bool m_IsEditingEvent = false;
	char m_EventNameBuffer[256] = "";

	// Animation renames (old name, new name) not yet propagated to the scene - applied in Save().
	std::vector<std::pair<std::string, std::string>> m_PendingAnimationRenames;
};
