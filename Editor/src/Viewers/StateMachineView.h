#pragma once

#include "ViewerManager.h"

#include "Interfaces/ICopyable.h"
#include "Interfaces/ISaveable.h"
#include "Interfaces/IUndoable.h"
#include "BlackboardEditor.h"
#include "AI/StateMachine.h"
#include "History/SnapshotHistory.h"
#include "ImGui/Node Editor/imgui_node_editor.h"
#include "imgui/imgui_internal.h"
#include "Core/core.h"
#include "imgui/imgui.h"

#include <optional>
#include <filesystem>
#include <string>
#include <vector>

class StateMachineView : public View, public ICopyable, public ISaveable, public IUndoable
{
private:
	struct Node
	{
		int id = 0;
		int inputPinId = 0; // Drop target while a transition is being dragged
		int outputPinId = 0; // Handle that transitions are dragged from
		bool isEntry = false;
		bool isAnyState = false;
		ImVec2 position;
		std::string name;
		std::filesystem::path scriptPath;
	};

	// A transition between states or from Any State, or the arrow from the entry to the initial state. A state's
	// transitions are checked in the order they're in links.
	struct Link
	{
		int id = 0;
		int fromId = 0;
		int toId = 0;
		int fromPinId = 0;
		int toPinId = 0;
		std::vector<StateMachine::Condition> conditions;
	};

	struct EditorState
	{
		std::vector<Node> nodes;
		std::vector<Link> links;
		std::vector<BlackboardEntry> blackboard;
	};

public:
	StateMachineView(bool* show, const std::filesystem::path& filepath);
	~StateMachineView() = default;

	virtual void OnAttach() override;
	virtual void OnDetach() override;
	virtual void OnImGuiRender() override;
	virtual void OnReferenceRenamed(const std::filesystem::path& oldPath, const std::filesystem::path& newPath) override;

	// Inherited via ICopyable
	virtual void Copy() override;
	virtual void Cut() override;
	virtual void Paste() override;
	virtual void Duplicate() override;
	virtual void Delete() override;
	virtual bool HasSelection() const override;
	virtual void SelectAll() override;
	virtual bool IsReadOnly() const override;

	// Inherited via ISaveable
	virtual void Save() override;
	virtual void SaveAs() override;
	virtual bool NeedsSaving() override;

	// Inherited via IUndoable
	virtual void Undo(int asteps) override;
	virtual void Redo(int asteps) override;
	virtual bool CanUndo() const override;
	virtual bool CanRedo() const override;

private:
	int GetNextId() { return m_NextId++; }

	void DrawNodeEditor();
	void DrawNode(const Node& node);
	void DrawLinkPins(const Node& node);
	void DrawArrowMarks();
	std::string GetNodeSummary(const Node& node) const;
	void DrawLinkTooltip();
	void DrawProperties();
	void DrawStateProperties(Node& node);
	void DrawAnyStateProperties(const Node& node);
	void DrawChangesTo(const Node& node);
	void DrawTransitionProperties(Link& link);
	void DrawCondition(StateMachine::Condition& condition, bool& changed, bool& finished);
	std::string GetConditionSummary(const StateMachine::Condition& condition) const;
	std::string GetTransitionSummary(const Link& link) const;
	void FinishEdit(const EditorState& before, bool changed, bool finished);
	void HandleCreate();
	void HandleDelete();
	void SyncNodePositions();

	Node* SpawnState(const ImVec2& position, const std::string& name);
	Node* FindNode(int id);
	const Node* FindNode(int id) const;
	Node* FindNodeByPin(NodeEditor::PinId pinId, bool* isOutput = nullptr);
	Node* GetEntry();
	const Node* GetAnyState() const;
	Link* FindLink(int id);
	const Link* FindLink(int fromId, int toId) const;
	// Every transition between two states one way, drawn as one arrow: the first of them, checked first
	std::vector<const Link*> GetArrow(const Link& link) const;
	bool IsDrawn(const Link& link) const { return FindLink(link.fromId, link.toId) == &link; }
	bool GetArrowPivots(const Link& link, ImRect& fromPivot, ImRect& toPivot) const;
	std::vector<int> WithWholeArrows(const std::vector<int>& linkIds) const;
	const Node* GetInitialState() const;
	ImRect GetNodeRect(const Node& node) const;
	std::string MakeUniqueName(const std::string& base) const;
	bool CanLink(const Node* from, const Node* to) const;
	Link& AddLink(int fromId, int toId);
	void MoveTransition(int linkId, int direction);
	void SetInitialState(int nodeId);
	void RenameState(int nodeId, const std::string& newName);
	void OnBlackboardKeyRenamed(const std::string& oldKey, const std::string& newKey);
	void RemoveNodes(const std::vector<int>& nodeIds, const std::vector<int>& linkIds);

	std::vector<int> GetSelectedNodeIds() const;
	std::vector<int> GetSelectedLinkIds() const;

	std::string SerializeNodes(const std::vector<int>& nodeIds);
	bool PasteNodes(const std::string& text, std::optional<ImVec2> position);

	void Commit(const EditorState& before);
	void RestoreState(const EditorState& state);
	bool IsDirty() const { return m_History.IsDirty(); }

	void BuildGraph(Ref<StateMachine> stateMachine);
	void AutoLayout();
	Ref<StateMachine> BuildStateMachine() const;

	bool* m_Show;

	std::filesystem::path m_SavePath;
	// The file it was opened from, when that's in a newer format and mustn't be saved over
	std::filesystem::path m_NewerFormatPath;

	NodeEditor::EditorContext* m_NodeEditorContext = nullptr;

	int m_NextId = 1;

	EditorState m_State;
	std::vector<int> m_PendingPositions;
	std::vector<int> m_PendingSelection;
	int m_PendingLinkSelection = 0;
	int m_SelectedTransitionId = 0; // the transition shown of the selected arrow's
	bool m_ClearSelection = false;
	bool m_NavigateToContent = true;
	bool m_IsCreatingLink = false;

	SnapshotHistory<EditorState> m_History;
	std::optional<EditorState> m_EditBefore;

	int m_RenamingNodeId = 0;
	std::string m_RenameBuffer;
	BlackboardEditor m_BlackboardEditor;

	std::optional<std::string> m_PendingPaste;
	bool m_PasteAtMouse = false;
	ImVec2 m_CanvasMin;
	ImVec2 m_CanvasMax;

	int m_ContextNodeId = 0;
	int m_ContextLinkId = 0;
	ImVec2 m_NewNodePosition;
};
