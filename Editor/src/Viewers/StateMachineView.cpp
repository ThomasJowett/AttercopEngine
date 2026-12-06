#include "StateMachineView.h"

#include "IconsFontAwesome6.h"
#include "MainDockSpace.h"
#include "AI/StateMachine.h"
#include "AI/StateMachineSerializer.h"
#include "FileSystem/FileDialog.h"
#include "FileSystem/WebProject.h"
#include "ImGui/ImGuiFileEdit.h"
#include "ImGui/ImGuiUtilities.h"
#include "ImGui/Node Editor/imgui_extra_math.h"
#include "Utilities/FileUtils.h"
#include "TinyXml2/tinyxml2.h"

#include <algorithm>
#include <iterator>
#include <set>
#include <unordered_map>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <spdlog/fmt/fmt.h>
#include <utility>
#include "ImGui/ImGuiShortcut.h"
#include "AI/BehaviourTree.h"
#include "AI/Tasks.h"
#include "Core/Application.h"
#include "Logging/Logger.h"
#include "Viewers/BlackboardEditor.h"
#include "Viewers/ViewerManager.h"
#include "math/Vector2f.h"

namespace
{
const ImColor c_EntryColour(110, 210, 120);
const ImColor c_AnyStateColour(235, 150, 70);
const ImColor c_StateColour(70, 190, 210);
const ImColor c_TransitionColour(200, 210, 220);
const ImColor c_ManualTransitionColour(200, 210, 220, 90);
const ImColor c_WarningColour(255, 200, 80);
const ImColor c_ErrorColour(255, 90, 90);

constexpr float c_NodeWidth = 150.0f;
constexpr float c_EntryWidth = 90.0f;
constexpr float c_NodeRounding = 18.0f;
constexpr float c_ArrowSize = 10.0f;
constexpr float c_ParallelGap = 16.0f; // Gap between the arrows of two states that change to each other
constexpr int c_TooltipTransitions = 8; // An arrow's tooltip lists this many of its transitions
constexpr float c_LayoutSpacingX = 240.0f;
constexpr float c_LayoutSpacingY = 120.0f;
constexpr float c_PropertiesWidth = 260.0f;
constexpr const char* c_ClipboardTag = "StateMachineClipboard";
constexpr const char* c_DefaultStateName = "State";

using Condition = StateMachine::Condition;
using ValueType = BehaviourTree::SetBlackboard::ValueType;

const char* const c_ConditionTypeNames[] = { "Compare", "Trigger", "Time in state" };
const char* const c_ComparisonSymbols[] = { "==", "!=", "<", "<=", ">", ">=" };
constexpr const char* c_ReservedName = StateMachine::c_AnyState;

std::string GetTitle(bool isEntry, bool isAnyState, const std::string& name)
{
	if (isEntry)
		return ICON_FA_PLAY" Entry";
	if (isAnyState)
		return ICON_FA_ASTERISK" Any State";
	return std::string(ICON_FA_CIRCLE_DOT" ") + name;
}

BlackboardEntry ToEntry(const BehaviourTree::SetBlackboard::Value& value)
{
	BlackboardEntry entry;
	entry.type = (BlackboardType)value.type;
	entry.boolValue = value.boolValue;
	entry.intValue = value.intValue;
	entry.numberValue = value.numberValue;
	entry.stringValue = value.stringValue;
	entry.vectorValue = value.vectorValue;
	return entry;
}

BehaviourTree::SetBlackboard::Value ToValue(const BlackboardEntry& entry)
{
	BehaviourTree::SetBlackboard::Value value;
	value.type = (ValueType)entry.type;
	value.boolValue = entry.boolValue;
	value.intValue = entry.intValue;
	value.numberValue = entry.numberValue;
	value.stringValue = entry.stringValue;
	value.vectorValue = entry.vectorValue;
	return value;
}

std::string GetChangeStateCall(const std::string& name)
{
	return "StateMachine.ChangeState(\"" + name + "\")";
}

// Width of a node's contents, not counting the node editor's padding
float CalcNodeContentWidth(bool isState, const std::string& title, const std::string& summary)
{
	float width = std::max(isState ? c_NodeWidth : c_EntryWidth, ImGui::CalcTextSize(title.c_str()).x);
	return std::max(width, ImGui::CalcTextSize(summary.c_str()).x);
}

void ShowCreateLabel(const char* label, ImColor colour)
{
	ImGui::SetCursorPosY(ImGui::GetCursorPosY() - ImGui::GetTextLineHeight());
	ImVec2 size = ImGui::CalcTextSize(label);

	ImGuiStyle& style = ImGui::GetStyle();

	ImGui::SetCursorPos(ImGui::GetCursorPos() + ImVec2(style.ItemSpacing.x, -style.ItemSpacing.y));

	ImVec2 cursor = ImGui::GetCursorScreenPos();

	if (!std::isnan(cursor.x)) {
		ImVec2 rectMin = cursor - style.FramePadding;
		ImVec2 rectMax = cursor + size + style.FramePadding;

		ImGui::GetWindowDrawList()->AddRectFilled(rectMin, rectMax, colour, size.y * 0.15f);
		ImGui::TextUnformatted(label);
	}
}

// Pins that only anchor arrows still need an area to hit test, so they get a single pixel in the node's rounded corner
ImRect HiddenPinRect(const ImRect& nodeRect)
{
	return ImRect(nodeRect.Min, nodeRect.Min + ImVec2(1.0f, 1.0f));
}
}

/* ------------------------------------------------------------------------------------------------------------------ */

StateMachineView::StateMachineView(bool* show, const std::filesystem::path& filepath)
	:View("StateMachineView", filepath), m_Show(show),
	m_SavePath(std::filesystem::absolute(Application::GetOpenDocumentDirectory() / filepath))
{
	m_BlackboardEditor.showTriggers = true;
	m_BlackboardEditor.onRename = [this](const std::string& oldKey, const std::string& newKey) { OnBlackboardKeyRenamed(oldKey, newKey); };
}

void StateMachineView::OnAttach()
{
	SetWindowName(ICON_FA_DIAGRAM_PROJECT);

	NodeEditor::Config config;
	config.SettingsFile = "";
	m_NodeEditorContext = NodeEditor::CreateEditor(&config);

	Ref<StateMachine> stateMachine = StateMachineSerializer::Deserialize(m_SavePath);

	if (stateMachine) {
		if (stateMachine->IsNewerFormat())
			m_NewerFormatPath = m_SavePath;
		BuildGraph(stateMachine);
	}
	else {
		ViewerManager::CloseViewer(m_Filepath);
	}
}

void StateMachineView::OnDetach()
{
	NodeEditor::DestroyEditor(m_NodeEditorContext);
	m_NodeEditorContext = nullptr;
}

void StateMachineView::OnImGuiRender()
{
	if (!*m_Show)
	{
		if (IsDirty())
		{
			ImGui::OpenPopup(GetPopupName("Save Prompt").c_str());
		}

		if (ImGui::BeginPopupModal(GetPopupName("Save Prompt").c_str()))
		{
			ImGui::TextUnformatted("Save unsaved changes?");
			if (ImGui::Button("Save"))
			{
				Save();
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button("Don't Save"))
			{
				m_History.MarkSaved();
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button("Cancel"))
			{
				*m_Show = true;
				ImGui::CloseCurrentPopup();
			}

			ImGui::EndPopup();
		}

		ViewerManager::CloseViewer(m_Filepath);
		return;
	}

	ImGuiWindowFlags flags = ImGuiWindowFlags_MenuBar;

	if (IsDirty())
		flags |= ImGuiWindowFlags_UnsavedDocument;

	ImGui::CentreNextWindowOnFirstUse(ImVec2(800, 600));

	if (ImGui::Begin(m_WindowName.c_str(), m_Show, flags))
	{
		if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows))
		{
			MainDockSpace::SetFocussedWindow(this);
		}

		if (ImGui::BeginMenuBar())
		{
			if (ImGui::BeginMenu("File"))
			{
				if (ImGui::MenuItem(ICON_FA_FLOPPY_DISK" Save"))
					Save();
				if (ImGui::MenuItem(ICON_FA_FILE_SIGNATURE" Save As"))
					SaveAs();
				ImGui::EndMenu();
			}

			if (ImGui::BeginMenu("Edit"))
			{
				if (ImGui::MenuItem(ICON_FA_ARROW_ROTATE_LEFT" Undo", ShortcutLabel("Z").c_str(), nullptr, CanUndo()))
					Undo(1);
				if (ImGui::MenuItem(ICON_FA_ARROW_ROTATE_RIGHT" Redo", ShortcutLabel("Y", "Shift + Z").c_str(), nullptr, CanRedo()))
					Redo(1);
				ImGui::Separator();//---------------------------------------------------------------

				if (ImGui::MenuItem(ICON_FA_SCISSORS" Cut", ShortcutLabel("X").c_str(), nullptr, HasSelection()))
					Cut();
				if (ImGui::MenuItem(ICON_FA_COPY" Copy", ShortcutLabel("C").c_str(), nullptr, HasSelection()))
					Copy();
				if (ImGui::MenuItem(ICON_FA_PASTE" Paste", ShortcutLabel("V").c_str(), nullptr, ImGui::GetClipboardText() != nullptr))
					Paste();
				if (ImGui::MenuItem(ICON_FA_CLONE" Duplicate", ShortcutLabel("D").c_str(), nullptr, HasSelection()))
					Duplicate();
				if (ImGui::MenuItem(ICON_FA_TRASH_CAN" Delete", "Del", nullptr, HasSelection()))
					Delete();
				ImGui::Separator();//---------------------------------------------------------------

				if (ImGui::MenuItem(ICON_FA_ARROW_POINTER" Select all", ShortcutLabel("A").c_str(), nullptr))
					SelectAll();
				ImGui::EndMenu();
			}

			if (ImGui::BeginMenu("View"))
			{
				if (ImGui::MenuItem(ICON_FA_EXPAND" Zoom to content"))
					m_NavigateToContent = true;
				if (ImGui::MenuItem(ICON_FA_SITEMAP" Auto layout"))
				{
					EditorState before = m_State;
					AutoLayout();
					Commit(before);
				}
				ImGui::EndMenu();
			}
			ImGui::EndMenuBar();
		}

		DrawNodeEditor();
		ImGui::SameLine();
		DrawProperties();
	}

	ImGui::End();
}

/* ------------------------------------------------------------------------------------------------------------------ */

void StateMachineView::DrawNodeEditor()
{
	ImVec2 canvasSize(std::max(ImGui::GetContentRegionAvail().x - c_PropertiesWidth, 100.0f), 0.0f);
	m_CanvasMin = ImGui::GetCursorScreenPos();
	m_CanvasMax = m_CanvasMin + ImVec2(canvasSize.x, ImGui::GetContentRegionAvail().y);
	bool mouseInCanvas = ImRect(m_CanvasMin, m_CanvasMax).Contains(ImGui::GetMousePos());

	NodeEditor::SetCurrentEditor(m_NodeEditorContext);
	NodeEditor::Begin("Node Editor", canvasSize);

	if (m_PendingPaste)
	{
		std::optional<ImVec2> position;
		if (m_PasteAtMouse && mouseInCanvas)
			position = ImGui::GetMousePos();
		PasteNodes(*m_PendingPaste, position);
		m_PendingPaste.reset();
	}

	if (m_ClearSelection)
	{
		NodeEditor::ClearSelection();
		m_ClearSelection = false;
	}

	for (int nodeId : m_PendingPositions)
	{
		if (Node* node = FindNode(nodeId))
			NodeEditor::SetNodePosition(node->id, node->position);
	}
	m_PendingPositions.clear();

	// Zero strength makes every link a straight line between the nodes' edges
	NodeEditor::PushStyleVar(NodeEditor::StyleVar_LinkStrength, 0.0f);
	NodeEditor::PushStyleVar(NodeEditor::StyleVar_NodeRounding, c_NodeRounding);

	for (const Node& node : m_State.nodes)
		DrawNode(node);

	// One arrow each way between two states, in the full colour if any of its transitions is automatic, dimmed if
	// they're all manual
	for (const Link& link : m_State.links)
	{
		const Node* from = FindNode(link.fromId);
		if (!from || !FindNode(link.toId) || !IsDrawn(link))
			continue;
		std::vector<const Link*> arrow = GetArrow(link);
		bool automatic = std::any_of(arrow.begin(), arrow.end(), [](const Link* transition) { return !transition->conditions.empty(); });
		ImColor colour = from->isEntry ? c_EntryColour : (automatic ? c_TransitionColour : c_ManualTransitionColour);
		NodeEditor::Link(link.id, link.fromPinId, link.toPinId, colour, 2.0f);
	}
	DrawArrowMarks();

	if (!m_PendingSelection.empty())
	{
		NodeEditor::ClearSelection();
		for (int nodeId : m_PendingSelection)
			NodeEditor::SelectNode(nodeId, true);
		m_PendingSelection.clear();
	}
	// A selected transition that isn't drawn, after a reorder or undo, selects its arrow instead
	for (int linkId : GetSelectedLinkIds())
	{
		const Link* link = FindLink(linkId);
		if (link && !IsDrawn(*link) && !m_PendingLinkSelection)
		{
			m_SelectedTransitionId = link->id;
			m_PendingLinkSelection = FindLink(link->fromId, link->toId)->id;
		}
	}
	if (m_PendingLinkSelection)
	{
		NodeEditor::ClearSelection();
		NodeEditor::SelectLink(m_PendingLinkSelection);
		m_PendingLinkSelection = 0;
	}

	if (m_NavigateToContent)
	{
		NodeEditor::NavigateToContent(0.0f);
		m_NavigateToContent = false;
	}

	HandleCreate();
	HandleDelete();

	SyncNodePositions();

	NodeEditor::PopStyleVar(2);

	ImVec2 mousePosition = ImGui::GetMousePos();

	NodeEditor::Suspend();
	NodeEditor::NodeId contextNodeId = 0;
	NodeEditor::LinkId contextLinkId = 0;
	if (NodeEditor::ShowNodeContextMenu(&contextNodeId))
	{
		m_ContextNodeId = (int)contextNodeId.Get();
		ImGui::OpenPopup("Node Context Menu");
	}
	else if (NodeEditor::ShowLinkContextMenu(&contextLinkId))
	{
		m_ContextLinkId = (int)contextLinkId.Get();
		ImGui::OpenPopup("Link Context Menu");
	}
	else if (NodeEditor::ShowBackgroundContextMenu())
	{
		m_NewNodePosition = mousePosition;
		ImGui::OpenPopup("Canvas Context Menu");
	}

	if (ImGui::BeginPopup("Node Context Menu"))
	{
		if (Node* node = FindNode(m_ContextNodeId))
		{
			ImGui::TextDisabled("%s", node->isEntry ? "Entry" : (node->isAnyState ? "Any State" : node->name.c_str()));
			ImGui::Separator();
			bool isState = !node->isEntry && !node->isAnyState;
			if (ImGui::MenuItem(ICON_FA_CLONE" Duplicate", nullptr, false, isState))
				PasteNodes(SerializeNodes({ m_ContextNodeId }), std::nullopt);
			if (ImGui::MenuItem(ICON_FA_LINK_SLASH" Disconnect"))
			{
				std::vector<int> links;
				for (const Link& link : m_State.links)
					if (link.fromId == m_ContextNodeId || link.toId == m_ContextNodeId)
						links.push_back(link.id);
				RemoveNodes({}, links);
			}
			if (ImGui::MenuItem(ICON_FA_TRASH_CAN" Delete", nullptr, false, isState))
				RemoveNodes({ m_ContextNodeId }, {});
		}
		ImGui::EndPopup();
	}

	if (ImGui::BeginPopup("Link Context Menu"))
	{
		if (ImGui::MenuItem(ICON_FA_TRASH_CAN" Delete"))
			RemoveNodes({}, WithWholeArrows({ m_ContextLinkId }));
		ImGui::EndPopup();
	}

	if (ImGui::BeginPopup("Canvas Context Menu"))
	{
		if (ImGui::MenuItem(ICON_FA_PLUS" Add State"))
		{
			EditorState before = m_State;
			Node* node = SpawnState(m_NewNodePosition, c_DefaultStateName);
			const ImVec4& padding = NodeEditor::GetStyle().NodePadding;
			node->position.x = std::floor(node->position.x - (c_NodeWidth + padding.x + padding.z) * 0.5f);
			node->position.y = std::floor(node->position.y - ImGui::GetTextLineHeight());
			m_PendingSelection = { node->id };
			Commit(before);
		}
		if (ImGui::MenuItem(ICON_FA_PASTE" Paste", nullptr, false, ImGui::GetClipboardText() != nullptr))
		{
			if (const char* text = ImGui::GetClipboardText())
				PasteNodes(text, m_NewNodePosition);
		}
		ImGui::EndPopup();
	}
	NodeEditor::Resume();

	NodeEditor::End();
	DrawLinkTooltip();
	NodeEditor::SetCurrentEditor(nullptr);
}

void StateMachineView::DrawLinkTooltip()
{
	if (m_IsCreatingLink || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) || !ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows))
		return;

	const Link* link = FindLink((int)NodeEditor::GetHoveredLink().Get());
	const Node* from = link ? FindNode(link->fromId) : nullptr;
	const Node* to = link ? FindNode(link->toId) : nullptr;
	if (!from || !to)
		return;

	if (ImGui::BeginTooltip())
	{
		if (from->isEntry)
		{
			ImGui::Text("Starts in %s", to->name.c_str());
		}
		else
		{
			ImGui::Text("%s -> %s", from->isAnyState ? "Any State" : from->name.c_str(), to->name.c_str());
			std::vector<const Link*> arrow = GetArrow(*link);
			if (arrow.size() == 1)
			{
				if (link->conditions.empty())
					ImGui::TextDisabled("Manual: only taken when a script calls ChangeState");
				for (const Condition& condition : link->conditions)
					ImGui::BulletText("%s", GetConditionSummary(condition).c_str());
			}
			else
			{
				ImGui::TextDisabled("%d transitions, checked in this order", (int)arrow.size());
				for (size_t i = 0; i < arrow.size() && i < (size_t)c_TooltipTransitions; ++i)
					ImGui::Text("%d. %s", (int)i + 1, GetTransitionSummary(*arrow[i]).c_str());
				if (arrow.size() > (size_t)c_TooltipTransitions)
					ImGui::TextDisabled("and %d more", (int)arrow.size() - c_TooltipTransitions);
			}
		}
		ImGui::EndTooltip();
	}
}

/* ------------------------------------------------------------------------------------------------------------------ */

std::string StateMachineView::GetNodeSummary(const Node& node) const
{
	if (node.isEntry)
	{
		const Node* initial = GetInitialState();
		return initial ? std::string() : "No initial state";
	}
	if (node.isAnyState)
		return std::string();
	return node.scriptPath.empty() ? "No script" : node.scriptPath.filename().string();
}

void StateMachineView::DrawNode(const Node& node)
{
	const bool isState = !node.isEntry && !node.isAnyState;
	const ImColor colour = node.isEntry ? c_EntryColour : (node.isAnyState ? c_AnyStateColour : c_StateColour);

	std::string title = GetTitle(node.isEntry, node.isAnyState, node.name);
	std::string summary = GetNodeSummary(node);
	bool isWarning = !isState || node.scriptPath.empty();

	float width = CalcNodeContentWidth(isState, title, summary);
	ImRect nodeRect = GetNodeRect(node);

	NodeEditor::PushStyleColor(NodeEditor::StyleColor_NodeBorder, colour);
	NodeEditor::BeginNode(node.id);
	ImGui::PushID(node.id);

	ImDrawList* drawList = ImGui::GetWindowDrawList();

	// Title is centred, as states have no left to right order
	float titleWidth = ImGui::CalcTextSize(title.c_str()).x;
	ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, (width - titleWidth) * 0.5f));
	ImGui::TextUnformatted(title.c_str());
	ImRect titleRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());


	if (!summary.empty())
	{
		if (isWarning)
			ImGui::TextColored(c_WarningColour, ICON_FA_TRIANGLE_EXCLAMATION" %s", summary.c_str());
		else
			ImGui::TextDisabled("%s", summary.c_str());
	}

	// Transitions are dragged from the bar along the bottom
	const float handleHeight = ImGui::GetTextLineHeight() * 0.6f;
	ImGui::Dummy(ImVec2(width, handleHeight));
	ImRect handleRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
	ImColor handleColour = colour;
	handleColour.Value.w = 0.5f;
	drawList->AddRectFilled(handleRect.Min, handleRect.Max, handleColour, handleHeight * 0.5f);
	NodeEditor::BeginPin(node.outputPinId, NodeEditor::PinKind::Output);
	NodeEditor::PinPivotRect(nodeRect.Min, nodeRect.Max);
	NodeEditor::PinRect(handleRect.Min, handleRect.Max);
	NodeEditor::EndPin();

	// While a transition is dragged the whole state accepts it, otherwise it would block dragging the state
	if (isState)
	{
		ImRect dropRect = m_IsCreatingLink && nodeRect.GetArea() > 0.0f ? nodeRect : HiddenPinRect(nodeRect);
		NodeEditor::BeginPin(node.inputPinId, NodeEditor::PinKind::Input);
		NodeEditor::PinPivotRect(nodeRect.Min, nodeRect.Max);
		NodeEditor::PinRect(dropRect.Min, dropRect.Max);
		NodeEditor::EndPin();
	}

	DrawLinkPins(node);

	ImGui::PopID();
	NodeEditor::EndNode();
	NodeEditor::PopStyleColor();

	// Tinted title band across the full node width, drawn behind the node contents
	if (ImDrawList* background = NodeEditor::GetNodeBackgroundDrawList(node.id))
	{
		ImVec2 nodeMin = NodeEditor::GetNodePosition(node.id);
		ImVec2 nodeMax = nodeMin + NodeEditor::GetNodeSize(node.id);
		float padding = ImGui::GetStyle().ItemSpacing.y * 0.5f;
		ImColor bandColour = colour;
		bandColour.Value.w = 0.35f;
		background->AddRectFilled(ImVec2(nodeMin.x + 1.0f, nodeMin.y + 1.0f), ImVec2(nodeMax.x - 1.0f, titleRect.Max.y + padding), bandColour,
			c_NodeRounding - 1.0f, ImDrawFlags_RoundCornersTop);
	}
}

void StateMachineView::DrawLinkPins(const Node& node)
{
	// Every arrow gets its own pair of pins, so each runs edge to edge between its two nodes
	for (const Link& link : m_State.links)
	{
		const bool isFrom = link.fromId == node.id;
		if ((!isFrom && link.toId != node.id) || !IsDrawn(link))
			continue;

		ImRect fromPivot, toPivot;
		if (!GetArrowPivots(link, fromPivot, toPivot))
			continue;
		ImRect pivot = isFrom ? fromPivot : toPivot;

		ImRect hidden = HiddenPinRect(GetNodeRect(node));
		if (isFrom)
		{
			NodeEditor::BeginPin(link.fromPinId, NodeEditor::PinKind::Output);
		}
		else
		{
			NodeEditor::PushStyleVar(NodeEditor::StyleVar_PinArrowSize, c_ArrowSize);
			NodeEditor::PushStyleVar(NodeEditor::StyleVar_PinArrowWidth, c_ArrowSize);
			NodeEditor::BeginPin(link.toPinId, NodeEditor::PinKind::Input);
			NodeEditor::PopStyleVar(2);
		}
		NodeEditor::PinPivotRect(pivot.Min, pivot.Max);
		NodeEditor::PinRect(hidden.Min, hidden.Max);
		NodeEditor::EndPin();
	}
}

void StateMachineView::DrawArrowMarks()
{
	// An arrow with more than one transition gets a second arrowhead behind the node editor's, and their count
	// when there are more than two
	for (const Link& link : m_State.links)
	{
		if (!IsDrawn(link))
			continue;
		std::vector<const Link*> arrow = GetArrow(link);
		ImRect fromPivot, toPivot;
		if (arrow.size() < 2 || !GetArrowPivots(link, fromPivot, toPivot))
			continue;
		ImDrawList* drawList = NodeEditor::GetNodeBackgroundDrawList(link.toId);
		if (!drawList)
			continue;

		// The same line the node editor draws: it ends where its arrowhead starts
		ImLine line = ImRect_ClosestLine(fromPivot, toPivot, 0.0f, c_ArrowSize);
		ImVec2 delta = line.B - line.A;
		float length = ImSqrt(delta.x * delta.x + delta.y * delta.y);
		if (length < c_ArrowSize * 2.0f)
			continue;
		ImVec2 direction = delta / length;
		ImVec2 normal(-direction.y, direction.x);

		bool automatic = std::any_of(arrow.begin(), arrow.end(), [](const Link* transition) { return !transition->conditions.empty(); });
		ImColor colour = automatic ? c_TransitionColour : c_ManualTransitionColour;

		const float gap = 2.0f;
		ImVec2 tip = line.B - direction * gap;
		ImVec2 base = tip - direction * c_ArrowSize;
		drawList->AddTriangleFilled(base + normal * (c_ArrowSize * 0.5f), base - normal * (c_ArrowSize * 0.5f), tip, colour);

		if (arrow.size() > 2)
		{
			// On the outside of a pair of arrows between two states that change to each other
			std::string count = std::to_string(arrow.size());
			ImVec2 textSize = ImGui::CalcTextSize(count.c_str());
			ImVec2 centre = base - normal * (c_ArrowSize + textSize.y * 0.5f);
			ImVec2 textMin = centre - textSize * 0.5f;
			ImVec2 padding(3.0f, 1.0f);
			drawList->AddRectFilled(textMin - padding, textMin + textSize + padding, ImColor(30, 30, 35, 200), textSize.y * 0.5f);
			drawList->AddText(textMin, colour, count.c_str());
		}
	}
}

/* ------------------------------------------------------------------------------------------------------------------ */

void StateMachineView::HandleCreate()
{
	m_IsCreatingLink = false;

	if (NodeEditor::BeginCreate(ImColor(255, 255, 255), 2.0f))
	{
		m_IsCreatingLink = true;

		NodeEditor::PinId startPinId = 0, endPinId = 0;
		if (NodeEditor::QueryNewLink(&startPinId, &endPinId))
		{
			bool startIsOutput = false, endIsOutput = false;
			Node* startNode = FindNodeByPin(startPinId, &startIsOutput);
			Node* endNode = FindNodeByPin(endPinId, &endIsOutput);

			if (startNode && endNode)
			{
				Node* from = startIsOutput ? startNode : endNode;
				Node* to = startIsOutput ? endNode : startNode;

				if (startIsOutput == endIsOutput)
				{
					ShowCreateLabel(ICON_FA_XMARK" Incompatible pins", ImColor(45, 32, 32, 180));
					NodeEditor::RejectNewItem(ImColor(255, 0, 0), 2.0f);
				}
				else if (from == to)
				{
					ShowCreateLabel(ICON_FA_XMARK" Can't change to itself", ImColor(45, 32, 32, 180));
					NodeEditor::RejectNewItem(ImColor(255, 0, 0), 2.0f);
				}
				else if (!CanLink(from, to))
				{
					ShowCreateLabel(ICON_FA_XMARK" Not a state", ImColor(45, 32, 32, 180));
					NodeEditor::RejectNewItem(ImColor(255, 0, 0), 2.0f);
				}
				else
				{
					const char* label = ICON_FA_PLUS" Add transition";
					if (from->isEntry)
						label = ICON_FA_PLAY" Set initial state";
					else if (FindLink(from->id, to->id))
						label = ICON_FA_PLUS" Add another transition, either can fire";
					ShowCreateLabel(label, ImColor(32, 45, 32, 180));
					if (NodeEditor::AcceptNewItem(ImColor(128, 255, 128), 4.0f))
					{
						EditorState before = m_State;
						AddLink(from->id, to->id);
						Commit(before);
					}
				}
			}
		}

		NodeEditor::PinId pinId = 0;
		if (NodeEditor::QueryNewNode(&pinId))
		{
			bool isOutput = false;
			Node* node = FindNodeByPin(pinId, &isOutput);
			if (node && isOutput)
			{
				ShowCreateLabel(ICON_FA_PLUS" Add state", ImColor(32, 45, 32, 180));

				if (NodeEditor::AcceptNewItem())
				{
					EditorState before = m_State;
					int fromId = node->id;
					Node* newNode = SpawnState(ImGui::GetMousePos(), c_DefaultStateName);
					int newId = newNode->id;
					newNode->position.y = std::floor(newNode->position.y - ImGui::GetTextLineHeight());
					AddLink(fromId, newId);
					Commit(before);
					m_PendingSelection = { newId };
				}
			}
		}
	}
	NodeEditor::EndCreate();
}

/* ------------------------------------------------------------------------------------------------------------------ */

void StateMachineView::HandleDelete()
{
	if (NodeEditor::BeginDelete())
	{
		std::vector<int> deletedLinks;
		NodeEditor::LinkId linkId = 0;
		while (NodeEditor::QueryDeletedLink(&linkId))
		{
			if (NodeEditor::AcceptDeletedItem())
				deletedLinks.push_back((int)linkId.Get());
		}

		std::vector<int> deletedNodes;
		NodeEditor::NodeId nodeId = 0;
		while (NodeEditor::QueryDeletedNode(&nodeId))
		{
			Node* node = FindNode((int)nodeId.Get());
			if (node && (node->isEntry || node->isAnyState))
				NodeEditor::RejectDeletedItem();
			else if (NodeEditor::AcceptDeletedItem())
				deletedNodes.push_back((int)nodeId.Get());
		}

		if (!deletedLinks.empty() || !deletedNodes.empty())
			RemoveNodes(deletedNodes, WithWholeArrows(deletedLinks));
	}
	NodeEditor::EndDelete();
}

/* ------------------------------------------------------------------------------------------------------------------ */

void StateMachineView::SyncNodePositions()
{
	// Moves are committed once the drag ends so a drag is one undo step
	if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
		return;

	std::optional<EditorState> before;
	for (Node& node : m_State.nodes)
	{
		ImVec2 position = NodeEditor::GetNodePosition(node.id);
		if (position.x == FLT_MAX)
			continue;

		if (std::abs(position.x - node.position.x) > 0.5f || std::abs(position.y - node.position.y) > 0.5f)
		{
			if (!before)
				before = m_State;
			node.position = position;
		}
	}

	if (before)
		Commit(*before);
}

/* ------------------------------------------------------------------------------------------------------------------ */

void StateMachineView::DrawProperties()
{
	ImGui::BeginChild("Properties", ImVec2(0, 0), true);

	std::vector<int> selectedNodes = GetSelectedNodeIds();
	std::vector<int> selectedLinks = GetSelectedLinkIds();

	Node* node = selectedNodes.size() == 1 ? FindNode(selectedNodes[0]) : nullptr;
	Link* link = selectedNodes.empty() && selectedLinks.size() == 1 ? FindLink(selectedLinks[0]) : nullptr;
	if (link)
	{
		// The arrow's transition picked in the panel, or its first
		std::vector<const Link*> arrow = GetArrow(*link);
		bool picked = std::any_of(arrow.begin(), arrow.end(), [&](const Link* transition) { return transition->id == m_SelectedTransitionId; });
		link = FindLink(picked ? m_SelectedTransitionId : arrow.front()->id);
		m_SelectedTransitionId = link->id;
	}

	if (node && node->isAnyState)
	{
		DrawAnyStateProperties(*node);
	}
	else if (node)
	{
		DrawStateProperties(*node);
	}
	else if (link)
	{
		DrawTransitionProperties(*link);
	}
	else
	{
		EditorState before = m_State;
		bool changed = false;
		bool finished = false;
		m_BlackboardEditor.Draw(m_State.blackboard, "Starting values, which transitions test and scripts set", changed, finished);
		FinishEdit(before, changed, finished);

		ImGui::Spacing();
		ImGui::SeparatorText(ICON_FA_CIRCLE_DOT" States");
		bool any = false;
		const Node* initial = GetInitialState();
		for (const Node& state : m_State.nodes)
		{
			if (state.isEntry || state.isAnyState)
				continue;
			any = true;
			std::string label = GetTitle(false, false, state.name) + (&state == initial ? " (initial)" : "");
			if (ImGui::Selectable((label + "##" + std::to_string(state.id)).c_str()))
				m_PendingSelection = { state.id };
		}
		if (!any)
			ImGui::TextDisabled("No states yet");

		ImGui::Spacing();
		ImGui::SeparatorText("Tips");
		if (selectedNodes.size() + selectedLinks.size() > 1)
			ImGui::TextDisabled("%d items selected.", (int)(selectedNodes.size() + selectedLinks.size()));
		ImGui::TextWrapped("Right click the canvas to add a state.");
		ImGui::TextWrapped("Drag from the bar under a state onto another state to draw a transition, or into space to add a linked state.");
		ImGui::TextWrapped("Drag from the Entry node onto a state to make it the state the machine starts in.");
		ImGui::TextWrapped("Select an arrow to give it conditions. An arrow with conditions fires on its own when they all pass; one without is taken only when a script calls StateMachine.ChangeState(\"Name\").");
		ImGui::TextWrapped("Any State's arrows apply from every state.");
	}

	ImGui::EndChild();
}

void StateMachineView::DrawStateProperties(Node& node)
{
	EditorState before = m_State;
	bool changed = false;
	bool finished = false;

	if (node.isEntry)
	{
		ImGui::TextColored(c_EntryColour, "%s", GetTitle(true, false, "").c_str());
		ImGui::TextWrapped("Where the state machine starts. Its arrow points at the initial state.");
		ImGui::Separator();

		const Node* initial = GetInitialState();
		ImGui::TextUnformatted("Initial state");
		ImGui::SetNextItemWidth(-FLT_MIN);
		if (ImGui::BeginCombo("##InitialState", initial ? initial->name.c_str() : "None"))
		{
			if (ImGui::Selectable("None", !initial))
			{
				SetInitialState(0);
				changed = finished = true;
			}
			for (const Node& state : m_State.nodes)
			{
				if (state.isEntry || state.isAnyState)
					continue;
				if (ImGui::Selectable((state.name + "##" + std::to_string(state.id)).c_str(), &state == initial))
				{
					SetInitialState(state.id);
					changed = finished = true;
				}
			}
			ImGui::EndCombo();
		}
		if (!initial)
			ImGui::TextColored(c_WarningColour, ICON_FA_TRIANGLE_EXCLAMATION" Nothing runs until an initial state is set");

		FinishEdit(before, changed, finished);
		return;
	}

	ImGui::TextColored(c_StateColour, "%s", GetTitle(false, false, node.name).c_str());
	ImGui::TextWrapped("Runs its script's OnStateEntry when entered, OnStateUpdate every frame while active, and OnStateExit when left.");
	ImGui::Separator();

	ImGui::PushItemWidth(-FLT_MIN);

	// Renames are applied when the field is released so partial names never reach the graph
	ImGui::TextUnformatted("Name");
	bool renaming = m_RenamingNodeId == node.id;
	char nameBuffer[256];
	strncpy(nameBuffer, renaming ? m_RenameBuffer.c_str() : node.name.c_str(), sizeof(nameBuffer) - 1);
	nameBuffer[sizeof(nameBuffer) - 1] = '\0';
	if (ImGui::InputText("##Name", nameBuffer, sizeof(nameBuffer)))
	{
		m_RenamingNodeId = node.id;
		m_RenameBuffer = nameBuffer;
		renaming = true;
	}
	ImGui::Tooltip("Scripts change to this state by name, so update their ChangeState calls when renaming");
	if (ImGui::IsItemDeactivated() && renaming)
	{
		RenameState(node.id, m_RenameBuffer);
		m_RenamingNodeId = 0;
		renaming = false;
	}
	if (renaming && m_RenameBuffer != node.name)
	{
		if (m_RenameBuffer.empty())
			ImGui::TextColored(c_ErrorColour, "Name can't be empty");
		else if (m_RenameBuffer == c_ReservedName)
			ImGui::TextColored(c_ErrorColour, "%s is reserved for the Any State node", c_ReservedName);
		else if (std::any_of(m_State.nodes.begin(), m_State.nodes.end(), [&](const Node& other) { return !other.isEntry && !other.isAnyState && other.name == m_RenameBuffer; }))
			ImGui::TextColored(c_ErrorColour, "Name already used");
	}

	// RenameState commits its own undo step
	Node* current = &node;
	before = m_State;

	ImGui::TextUnformatted("Script");
	std::filesystem::path scriptPath = current->scriptPath.empty() ? std::filesystem::path() : Application::GetOpenDocumentDirectory() / current->scriptPath;
	ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x);
	if (ImGui::FileSelect("##Script", scriptPath, FileType::SCRIPT))
	{
		current->scriptPath = FileUtils::RelativePath(scriptPath, Application::GetOpenDocumentDirectory());
		changed = finished = true;
	}
	ImGui::PopItemWidth();

	FinishEdit(before, changed, finished);

	DrawChangesTo(*current);

	ImGui::SeparatorText(ICON_FA_RIGHT_TO_BRACKET" Entered from");
	bool any = false;
	for (const Link& link : m_State.links)
	{
		if (link.toId != current->id)
			continue;
		if (const Node* from = FindNode(link.fromId))
		{
			any = true;
			ImGui::BulletText("%s", from->isEntry ? "Entry" : (from->isAnyState ? "Any State" : from->name.c_str()));
		}
	}
	if (!any)
		ImGui::TextDisabled("No transitions drawn to this state");
}

void StateMachineView::DrawAnyStateProperties(const Node& node)
{
	ImGui::TextColored(c_AnyStateColour, "%s", GetTitle(false, true, "").c_str());
	ImGui::TextWrapped("Its transitions apply from every state, and are checked before the current state's own. They never change to the state that's already active.");
	ImGui::Separator();
	DrawChangesTo(node);
}

void StateMachineView::DrawChangesTo(const Node& node)
{
	ImGui::SeparatorText(ICON_FA_RIGHT_LONG" Changes to");
	ImGui::TextDisabled(node.isAnyState ? "Checked in this order, before the state's own" : "Checked in this order, after Any State's");

	std::vector<int> outgoing;
	for (const Link& link : m_State.links)
		if (link.fromId == node.id && FindNode(link.toId))
			outgoing.push_back(link.id);

	std::optional<std::pair<int, int>> move;
	for (size_t i = 0; i < outgoing.size(); ++i)
	{
		const Link* link = FindLink(outgoing[i]);
		const Node* to = FindNode(link->toId);
		ImGui::PushID(link->id);

		ImGui::BeginDisabled(i == 0);
		if (ImGui::SmallButton(ICON_FA_ARROW_UP))
			move = { link->id, -1 };
		ImGui::EndDisabled();
		ImGui::Tooltip("Check this transition earlier");
		ImGui::SameLine();
		ImGui::BeginDisabled(i + 1 == outgoing.size());
		if (ImGui::SmallButton(ICON_FA_ARROW_DOWN))
			move = { link->id, 1 };
		ImGui::EndDisabled();
		ImGui::Tooltip("Check this transition later");
		ImGui::SameLine();
		if (ImGui::SmallButton(ICON_FA_COPY))
			ImGui::SetClipboardText(GetChangeStateCall(to->name).c_str());
		ImGui::Tooltip("Copy the ChangeState call");
		ImGui::SameLine();
		if (ImGui::Selectable(to->name.c_str()))
		{
			m_PendingLinkSelection = FindLink(link->fromId, link->toId)->id;
			m_SelectedTransitionId = link->id;
		}
		ImGui::Indent();
		ImGui::TextDisabled("%s", GetTransitionSummary(*link).c_str());
		ImGui::Unindent();
		ImGui::PopID();
	}
	if (outgoing.empty())
		ImGui::TextDisabled("No transitions drawn from this state");

	if (move)
		MoveTransition(move->first, move->second);
}

void StateMachineView::DrawTransitionProperties(Link& link)
{
	const Node* from = FindNode(link.fromId);
	const Node* to = FindNode(link.toId);
	if (!from || !to)
		return;

	if (from->isEntry)
	{
		ImGui::TextColored(c_EntryColour, ICON_FA_PLAY" Initial state");
		ImGui::TextWrapped("The state machine starts in %s.", to->name.c_str());
		return;
	}

	const std::string fromName = from->isAnyState ? std::string("Any State") : from->name;
	ImGui::TextColored(c_TransitionColour, ICON_FA_RIGHT_LONG" Transition");
	ImGui::TextWrapped("%s to %s", fromName.c_str(), to->name.c_str());

	// Its place among the transitions checked from the same node
	int position = 0;
	int count = 0;
	for (const Link& other : m_State.links)
	{
		if (other.fromId != link.fromId)
			continue;
		++count;
		if (other.id == link.id)
			position = count;
	}
	if (count > 1)
		ImGui::TextDisabled("Checked %d of %d from %s", position, count, fromName.c_str());
	ImGui::Separator();

	// The transitions drawn as this arrow, either of which can fire
	std::vector<const Link*> arrow = GetArrow(link);
	int removeTransitionId = 0;
	bool addTransition = false;
	ImGui::SeparatorText(ICON_FA_RIGHT_LONG" Transitions on this arrow");
	for (size_t i = 0; i < arrow.size(); ++i)
	{
		const Link* transition = arrow[i];
		ImGui::PushID(transition->id);
		if (ImGui::SmallButton(ICON_FA_TRASH_CAN))
			removeTransitionId = transition->id;
		ImGui::Tooltip("Remove this transition");
		ImGui::SameLine();
		std::string label = std::to_string(i + 1) + ". " + GetTransitionSummary(*transition);
		if (ImGui::Selectable(label.c_str(), transition->id == link.id))
			m_SelectedTransitionId = transition->id;
		ImGui::PopID();
	}
	if (ImGui::Button(ICON_FA_PLUS" Add transition", ImVec2(-FLT_MIN, 0)))
		addTransition = true;
	ImGui::Tooltip("Another transition between the same states, for when either set of conditions should fire it");
	if (arrow.size() > 1)
		ImGui::TextDisabled("Editing transition %d", (int)(std::find(arrow.begin(), arrow.end(), &link) - arrow.begin()) + 1);

	EditorState before = m_State;
	bool changed = false;
	bool finished = false;

	ImGui::SeparatorText(ICON_FA_LIST_CHECK" Conditions");
	if (link.conditions.empty())
	{
		ImGui::TextWrapped("None, so this is a manual transition: it never fires on its own, and is taken only when a script calls:");
	}
	else
	{
		ImGui::TextDisabled("Fires on its own when all of these pass");
	}

	std::optional<size_t> removeIndex;
	std::optional<std::pair<size_t, size_t>> swap;
	for (size_t i = 0; i < link.conditions.size(); ++i)
	{
		ImGui::PushID((int)i);
		ImGui::BeginDisabled(i == 0);
		if (ImGui::SmallButton(ICON_FA_ARROW_UP))
			swap = { i, i - 1 };
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::BeginDisabled(i + 1 == link.conditions.size());
		if (ImGui::SmallButton(ICON_FA_ARROW_DOWN))
			swap = { i, i + 1 };
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (ImGui::SmallButton(ICON_FA_TRASH_CAN))
			removeIndex = i;
		ImGui::Tooltip("Remove this condition");

		DrawCondition(link.conditions[i], changed, finished);
		ImGui::PopID();
		ImGui::Separator();
	}

	if (ImGui::Button(ICON_FA_PLUS" Add condition", ImVec2(-FLT_MIN, 0)))
	{
		Condition condition;
		condition.type = Condition::Type::TimeInState;
		link.conditions.push_back(condition);
		changed = finished = true;
	}

	if (swap)
	{
		std::swap(link.conditions[swap->first], link.conditions[swap->second]);
		changed = finished = true;
	}
	if (removeIndex)
	{
		link.conditions.erase(link.conditions.begin() + (std::ptrdiff_t)*removeIndex);
		changed = finished = true;
	}

	ImGui::Spacing();
	if (!link.conditions.empty())
		ImGui::TextWrapped("A script can also take it by calling:");
	std::string call = GetChangeStateCall(to->name);
	ImGui::TextDisabled("%s", call.c_str());
	if (ImGui::Button(ICON_FA_COPY" Copy"))
		ImGui::SetClipboardText(call.c_str());

	FinishEdit(before, changed, finished);

	// Last, as both change the links the panel was drawn from
	if (addTransition)
	{
		EditorState beforeAdd = m_State;
		const int fromId = link.fromId;
		const int toId = link.toId;
		m_SelectedTransitionId = AddLink(fromId, toId).id;
		Commit(beforeAdd);
	}
	else if (removeTransitionId)
	{
		const int fromId = link.fromId;
		const int toId = link.toId;
		RemoveNodes({}, { removeTransitionId });
		if (const Link* remaining = FindLink(fromId, toId))
			m_PendingLinkSelection = remaining->id;
	}
}

void StateMachineView::DrawCondition(Condition& condition, bool& changed, bool& finished)
{
	ImGui::PushItemWidth(-FLT_MIN);

	int type = (int)condition.type;
	if (ImGui::Combo("##ConditionType", &type, c_ConditionTypeNames, IM_ARRAYSIZE(c_ConditionTypeNames)) && type != (int)condition.type)
	{
		Condition replacement;
		replacement.type = (Condition::Type)type;
		replacement.key = condition.key;
		if (const BlackboardEntry* entry = FindBlackboardEntry(m_State.blackboard, condition.key); entry && replacement.type == Condition::Type::Compare)
			replacement.value = ToValue(*entry);
		condition = replacement;
		changed = finished = true;
	}

	switch (condition.type)
	{
	case Condition::Type::Compare:
	{
		BlackboardEditor::KeyComboOptions options;
		options.anyType = true;
		options.missingTooltip = "Reads as false, 0 or empty until a script sets it";
		ImGui::TextUnformatted("Key");
		if (BlackboardEditor::KeyCombo("##Key", condition.key, (BlackboardType)condition.value.type, m_State.blackboard, options))
		{
			// The condition takes the type of the key it tests
			if (const BlackboardEntry* entry = FindBlackboardEntry(m_State.blackboard, condition.key); entry && (ValueType)entry->type != condition.value.type)
				condition.value = ToValue(*entry);
			changed = finished = true;
		}
		if (const BlackboardEntry* entry = FindBlackboardEntry(m_State.blackboard, condition.key); entry && (ValueType)entry->type != condition.value.type)
		{
			if (ImGui::SmallButton((std::string("Compare as a ") + GetBlackboardTypeName(entry->type)).c_str()))
			{
				condition.value = ToValue(*entry);
				changed = finished = true;
			}
		}
		if (!StateMachine::IsComparisonAllowed(condition.value.type, condition.comparison))
			condition.comparison = Condition::Comparison::Equal;

		ImGui::TextUnformatted("Is");
		if (ImGui::BeginCombo("##Comparison", c_ComparisonSymbols[(int)condition.comparison]))
		{
			for (int i = 0; i < (int)std::size(c_ComparisonSymbols); ++i)
			{
				Condition::Comparison comparison = (Condition::Comparison)i;
				if (!StateMachine::IsComparisonAllowed(condition.value.type, comparison))
					continue;
				if (ImGui::Selectable(c_ComparisonSymbols[i], comparison == condition.comparison))
				{
					condition.comparison = comparison;
					changed = finished = true;
				}
			}
			ImGui::EndCombo();
		}

		BlackboardEntry entry = ToEntry(condition.value);
		bool valueChanged = false;
		BlackboardEditor::DrawValue(entry, valueChanged, finished);
		if (valueChanged)
		{
			condition.value = ToValue(entry);
			changed = true;
		}
		break;
	}
	case Condition::Type::Trigger:
	{
		BlackboardEditor::KeyComboOptions options;
		options.triggersOnly = true;
		options.missingTooltip = "Reads as false until a script sets it";
		ImGui::TextUnformatted("Trigger");
		if (BlackboardEditor::KeyCombo("##Trigger", condition.key, BlackboardType::Bool, m_State.blackboard, options))
			changed = finished = true;
		break;
	}
	case Condition::Type::TimeInState:
		ImGui::TextUnformatted("At least (s)");
		changed |= ImGui::DragFloat("##MinTime", &condition.minTime, 0.05f, 0.0f, FLT_MAX, "%.2f");
		finished |= ImGui::IsItemDeactivatedAfterEdit();
		break;
	}

	ImGui::PopItemWidth();
}

std::string StateMachineView::GetConditionSummary(const Condition& condition) const
{
	std::string warning;
	if (condition.type != Condition::Type::TimeInState)
	{
		const BlackboardEntry* entry = FindBlackboardEntry(m_State.blackboard, condition.key);
		BlackboardType expected = condition.type == Condition::Type::Trigger ? BlackboardType::Bool : (BlackboardType)condition.value.type;
		if (!entry)
			warning = " (not in the blackboard)";
		else if (entry->type != expected)
			warning = std::string(" (a ") + GetBlackboardTypeName(entry->type) + ", not a " + GetBlackboardTypeName(expected) + ")";
	}

	switch (condition.type)
	{
	case Condition::Type::Compare:
		return condition.key + " " + c_ComparisonSymbols[(int)condition.comparison] + " " + FormatBlackboardValue(ToEntry(condition.value)) + warning;
	case Condition::Type::Trigger:
		return condition.key + " is triggered" + warning;
	case Condition::Type::TimeInState:
		return fmt::format("In the state for {:g}s", condition.minTime);
	}
	return std::string();
}

std::string StateMachineView::GetTransitionSummary(const Link& link) const
{
	if (link.conditions.empty())
		return "Manual";
	std::string summary;
	for (const Condition& condition : link.conditions)
		summary += (summary.empty() ? "" : " and ") + GetConditionSummary(condition);
	return summary;
}

void StateMachineView::FinishEdit(const EditorState& before, bool changed, bool finished)
{
	// Continuous edits become one undo step when the widget is released
	if (changed && !m_EditBefore)
		m_EditBefore = before;
	if (finished && m_EditBefore)
	{
		Commit(*m_EditBefore);
		m_EditBefore.reset();
	}
}

/* ------------------------------------------------------------------------------------------------------------------ */

StateMachineView::Node* StateMachineView::SpawnState(const ImVec2& position, const std::string& name)
{
	std::string uniqueName = MakeUniqueName(name);
	Node& node = m_State.nodes.emplace_back();
	node.id = GetNextId();
	node.inputPinId = GetNextId();
	node.outputPinId = GetNextId();
	node.name = uniqueName;
	node.position = ImFloor(position);
	m_PendingPositions.push_back(node.id);
	return &node;
}

StateMachineView::Node* StateMachineView::FindNode(int id)
{
	for (Node& node : m_State.nodes)
		if (node.id == id)
			return &node;
	return nullptr;
}

const StateMachineView::Node* StateMachineView::FindNode(int id) const
{
	for (const Node& node : m_State.nodes)
		if (node.id == id)
			return &node;
	return nullptr;
}

StateMachineView::Node* StateMachineView::FindNodeByPin(NodeEditor::PinId pinId, bool* isOutput)
{
	int id = (int)pinId.Get();
	for (Node& node : m_State.nodes)
	{
		if (!node.isEntry && !node.isAnyState && node.inputPinId == id)
		{
			if (isOutput) *isOutput = false;
			return &node;
		}
		if (node.outputPinId == id)
		{
			if (isOutput) *isOutput = true;
			return &node;
		}
	}
	return nullptr;
}

StateMachineView::Node* StateMachineView::GetEntry()
{
	for (Node& node : m_State.nodes)
		if (node.isEntry)
			return &node;
	return nullptr;
}

const StateMachineView::Node* StateMachineView::GetAnyState() const
{
	for (const Node& node : m_State.nodes)
		if (node.isAnyState)
			return &node;
	return nullptr;
}

StateMachineView::Link* StateMachineView::FindLink(int id)
{
	for (Link& link : m_State.links)
		if (link.id == id)
			return &link;
	return nullptr;
}

const StateMachineView::Link* StateMachineView::FindLink(int fromId, int toId) const
{
	for (const Link& link : m_State.links)
		if (link.fromId == fromId && link.toId == toId)
			return &link;
	return nullptr;
}

std::vector<const StateMachineView::Link*> StateMachineView::GetArrow(const Link& link) const
{
	std::vector<const Link*> arrow;
	for (const Link& other : m_State.links)
		if (other.fromId == link.fromId && other.toId == link.toId)
			arrow.push_back(&other);
	return arrow;
}

bool StateMachineView::GetArrowPivots(const Link& link, ImRect& fromPivot, ImRect& toPivot) const
{
	const Node* from = FindNode(link.fromId);
	const Node* to = FindNode(link.toId);
	if (!from || !to)
		return false;

	fromPivot = GetNodeRect(*from);
	toPivot = GetNodeRect(*to);

	// Two states that change to each other get side by side arrows rather than one on top of the other
	if (FindLink(link.toId, link.fromId))
	{
		// Measured across the pair the same way whichever way the arrow points
		const bool forwards = link.fromId < link.toId;
		ImVec2 direction = forwards ? toPivot.GetCenter() - fromPivot.GetCenter() : fromPivot.GetCenter() - toPivot.GetCenter();
		float length = ImSqrt(direction.x * direction.x + direction.y * direction.y);
		if (length > 0.0f)
		{
			ImVec2 shift = ImVec2(-direction.y, direction.x) * ((forwards ? -0.5f : 0.5f) * c_ParallelGap / length);
			fromPivot.Translate(shift);
			toPivot.Translate(shift);
		}
	}
	return true;
}

std::vector<int> StateMachineView::WithWholeArrows(const std::vector<int>& linkIds) const
{
	std::vector<int> ids;
	for (int linkId : linkIds)
	{
		for (const Link& link : m_State.links)
		{
			if (link.id != linkId)
				continue;
			for (const Link* transition : GetArrow(link))
				if (std::find(ids.begin(), ids.end(), transition->id) == ids.end())
					ids.push_back(transition->id);
		}
	}
	return ids;
}

const StateMachineView::Node* StateMachineView::GetInitialState() const
{
	for (const Link& link : m_State.links)
	{
		const Node* from = FindNode(link.fromId);
		if (from && from->isEntry)
			return FindNode(link.toId);
	}
	return nullptr;
}

ImRect StateMachineView::GetNodeRect(const Node& node) const
{
	// Sizes are from the last frame, which is fine as a node's size only changes when it's edited
	ImVec2 position = NodeEditor::GetNodePosition(node.id);
	if (position.x == FLT_MAX)
		position = node.position;
	return ImRect(position, position + NodeEditor::GetNodeSize(node.id));
}

std::string StateMachineView::MakeUniqueName(const std::string& base) const
{
	std::string root = base.empty() ? c_DefaultStateName : base;
	auto isUsed = [&](const std::string& name)
		{
			return name == c_ReservedName
				|| std::any_of(m_State.nodes.begin(), m_State.nodes.end(), [&](const Node& node) { return !node.isEntry && !node.isAnyState && node.name == name; });
		};

	std::string name = root;
	for (int i = 1; isUsed(name); ++i)
		name = root + std::to_string(i);
	return name;
}

// More than one transition between the same states is allowed: either can fire
bool StateMachineView::CanLink(const Node* from, const Node* to) const
{
	return from && to && from != to && !to->isEntry && !to->isAnyState;
}

StateMachineView::Link& StateMachineView::AddLink(int fromId, int toId)
{
	// The entry points at only one state
	const Node* from = FindNode(fromId);
	if (from && from->isEntry)
		m_State.links.erase(std::remove_if(m_State.links.begin(), m_State.links.end(), [&](const Link& link) { return link.fromId == fromId; }), m_State.links.end());

	Link& link = m_State.links.emplace_back();
	link.id = GetNextId();
	link.fromId = fromId;
	link.toId = toId;
	link.fromPinId = GetNextId();
	link.toPinId = GetNextId();
	return link;
}

void StateMachineView::MoveTransition(int linkId, int direction)
{
	auto found = std::find_if(m_State.links.begin(), m_State.links.end(), [&](const Link& link) { return link.id == linkId; });
	if (found == m_State.links.end())
		return;

	// Swaps with the next transition from the same node, earlier or later
	const int fromId = found->fromId;
	auto other = found;
	do
	{
		if (direction < 0)
		{
			if (other == m_State.links.begin())
				return;
			--other;
		}
		else if (++other == m_State.links.end())
			return;
	} while (other->fromId != fromId);

	// Keeps the selected arrows selected when the swap changes which of their transitions is drawn
	std::vector<std::pair<int, int>> selectedArrows;
	for (int selectedId : GetSelectedLinkIds())
		if (const Link* selected = FindLink(selectedId))
			selectedArrows.emplace_back(selected->fromId, selected->toId);

	EditorState before = m_State;
	std::iter_swap(found, other);
	Commit(before);

	if (selectedArrows.size() == 1)
		if (const Link* drawn = FindLink(selectedArrows[0].first, selectedArrows[0].second))
			m_PendingLinkSelection = drawn->id;
}

void StateMachineView::SetInitialState(int nodeId)
{
	Node* entry = GetEntry();
	if (!entry)
		return;

	int entryId = entry->id;
	if (nodeId)
		AddLink(entryId, nodeId);
	else
		m_State.links.erase(std::remove_if(m_State.links.begin(), m_State.links.end(), [&](const Link& link) { return link.fromId == entryId; }), m_State.links.end());
}

void StateMachineView::RenameState(int nodeId, const std::string& newName)
{
	Node* node = FindNode(nodeId);
	if (!node || node->isEntry || node->isAnyState || newName.empty() || newName == node->name || newName == c_ReservedName)
		return;
	if (std::any_of(m_State.nodes.begin(), m_State.nodes.end(), [&](const Node& other) { return !other.isEntry && !other.isAnyState && other.name == newName; }))
		return;

	EditorState before = m_State;
	node->name = newName;
	Commit(before);
}

void StateMachineView::OnBlackboardKeyRenamed(const std::string& oldKey, const std::string& newKey)
{
	for (Link& link : m_State.links)
		for (Condition& condition : link.conditions)
			if (condition.type != Condition::Type::TimeInState && condition.key == oldKey)
				condition.key = newKey;
}

void StateMachineView::RemoveNodes(const std::vector<int>& nodeIds, const std::vector<int>& linkIds)
{
	EditorState before = m_State;

	auto contains = [](const std::vector<int>& ids, int id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); };

	m_State.nodes.erase(std::remove_if(m_State.nodes.begin(), m_State.nodes.end(), [&](const Node& node)
		{
			return !node.isEntry && !node.isAnyState && contains(nodeIds, node.id);
		}), m_State.nodes.end());
	m_State.links.erase(std::remove_if(m_State.links.begin(), m_State.links.end(), [&](const Link& link)
		{
			return contains(linkIds, link.id) || !FindNode(link.fromId) || !FindNode(link.toId);
		}), m_State.links.end());

	if (m_State.nodes.size() != before.nodes.size() || m_State.links.size() != before.links.size())
	{
		Commit(before);
		m_ClearSelection = true;
	}
}

std::vector<int> StateMachineView::GetSelectedNodeIds() const
{
	NodeEditor::SetCurrentEditor(m_NodeEditorContext);
	int count = NodeEditor::GetSelectedObjectCount();
	std::vector<NodeEditor::NodeId> selected(count);
	count = NodeEditor::GetSelectedNodes(selected.data(), count);

	std::vector<int> ids;
	for (int i = 0; i < count; ++i)
		ids.push_back((int)selected[i].Get());
	return ids;
}

std::vector<int> StateMachineView::GetSelectedLinkIds() const
{
	NodeEditor::SetCurrentEditor(m_NodeEditorContext);
	int count = NodeEditor::GetSelectedObjectCount();
	std::vector<NodeEditor::LinkId> selected(count);
	count = NodeEditor::GetSelectedLinks(selected.data(), count);

	std::vector<int> ids;
	for (int i = 0; i < count; ++i)
		ids.push_back((int)selected[i].Get());
	return ids;
}

/* ------------------------------------------------------------------------------------------------------------------ */

std::string StateMachineView::SerializeNodes(const std::vector<int>& nodeIds)
{
	tinyxml2::XMLDocument doc;
	tinyxml2::XMLElement* pRoot = doc.NewElement(c_ClipboardTag);
	doc.InsertFirstChild(pRoot);

	auto contains = [&](int id) { return std::find(nodeIds.begin(), nodeIds.end(), id) != nodeIds.end(); };

	for (const Node& node : m_State.nodes)
	{
		if (node.isEntry || node.isAnyState || !contains(node.id))
			continue;

		tinyxml2::XMLElement* pNode = pRoot->InsertNewChildElement("State");
		pNode->SetAttribute("Id", node.id);
		pNode->SetAttribute("Name", node.name.c_str());
		pNode->SetAttribute("Filepath", node.scriptPath.generic_string().c_str());
		pNode->SetAttribute("x", node.position.x);
		pNode->SetAttribute("y", node.position.y);
	}

	for (const Link& link : m_State.links)
	{
		if (!contains(link.fromId) || !contains(link.toId))
			continue;
		tinyxml2::XMLElement* pLink = pRoot->InsertNewChildElement("Transition");
		pLink->SetAttribute("From", link.fromId);
		pLink->SetAttribute("To", link.toId);
		StateMachineSerializer::SerializeConditions(pLink, link.conditions);
	}

	tinyxml2::XMLPrinter printer;
	doc.Accept(&printer);
	return printer.CStr();
}

bool StateMachineView::PasteNodes(const std::string& text, std::optional<ImVec2> position)
{
	tinyxml2::XMLDocument doc;
	if (doc.Parse(text.c_str(), text.size()) != tinyxml2::XML_SUCCESS)
		return false;

	tinyxml2::XMLElement* pRoot = doc.FirstChildElement(c_ClipboardTag);
	if (!pRoot)
		return false;

	EditorState before = m_State;

	struct PastedNode { int oldId; Node node; };
	std::vector<PastedNode> pasted;
	ImVec2 minPosition(FLT_MAX, FLT_MAX);

	for (tinyxml2::XMLElement* pNode = pRoot->FirstChildElement("State"); pNode; pNode = pNode->NextSiblingElement("State"))
	{
		Node node;
		node.position = ImVec2(pNode->FloatAttribute("x"), pNode->FloatAttribute("y"));
		if (const char* name = pNode->Attribute("Name"))
			node.name = name;
		if (const char* filepath = pNode->Attribute("Filepath"))
			node.scriptPath = filepath;

		minPosition = ImMin(minPosition, node.position);
		pasted.push_back({ pNode->IntAttribute("Id"), node });
	}

	if (pasted.empty())
		return false;

	ImVec2 offset = position ? *position - minPosition : ImVec2(40.0f, 40.0f);

	std::unordered_map<int, int> idMap;
	std::vector<int> newIds;
	for (const PastedNode& pastedNode : pasted)
	{
		Node* node = SpawnState(pastedNode.node.position + offset, pastedNode.node.name);
		node->scriptPath = pastedNode.node.scriptPath;
		idMap[pastedNode.oldId] = node->id;
		newIds.push_back(node->id);
	}

	for (tinyxml2::XMLElement* pLink = pRoot->FirstChildElement("Transition"); pLink; pLink = pLink->NextSiblingElement("Transition"))
	{
		auto from = idMap.find(pLink->IntAttribute("From"));
		auto to = idMap.find(pLink->IntAttribute("To"));
		if (from != idMap.end() && to != idMap.end())
			AddLink(from->second, to->second).conditions = StateMachineSerializer::DeserializeConditions(pLink, "the clipboard");
	}

	Commit(before);
	m_PendingSelection = newIds;
	return true;
}

/* ------------------------------------------------------------------------------------------------------------------ */

void StateMachineView::Copy()
{
	if (ImGui::GetIO().WantTextInput)
		return;

	std::vector<int> selected = GetSelectedNodeIds();
	if (!selected.empty())
		ImGui::SetClipboardText(SerializeNodes(selected).c_str());
}

void StateMachineView::Cut()
{
	if (ImGui::GetIO().WantTextInput)
		return;

	Copy();
	Delete();
}

void StateMachineView::Paste()
{
	if (ImGui::GetIO().WantTextInput)
		return;

	if (const char* text = ImGui::GetClipboardText())
	{
		m_PendingPaste = text;
		m_PasteAtMouse = true;
	}
}

void StateMachineView::Duplicate()
{
	if (ImGui::GetIO().WantTextInput)
		return;

	std::vector<int> selected = GetSelectedNodeIds();
	if (!selected.empty())
	{
		m_PendingPaste = SerializeNodes(selected);
		m_PasteAtMouse = false;
	}
}

void StateMachineView::Delete()
{
	if (ImGui::GetIO().WantTextInput)
		return;

	RemoveNodes(GetSelectedNodeIds(), WithWholeArrows(GetSelectedLinkIds()));
}

bool StateMachineView::HasSelection() const
{
	NodeEditor::SetCurrentEditor(m_NodeEditorContext);
	return NodeEditor::GetSelectedObjectCount() > 0;
}

void StateMachineView::SelectAll()
{
	for (const Node& node : m_State.nodes)
		m_PendingSelection.push_back(node.id);
}

bool StateMachineView::IsReadOnly() const
{
	return false;
}

/* ------------------------------------------------------------------------------------------------------------------ */

void StateMachineView::Save()
{
	if (!m_NewerFormatPath.empty() && m_SavePath == m_NewerFormatPath)
	{
		ENGINE_ERROR("Not saving {0}: it was saved by a newer version of Attercop, and saving would lose what this version can't read", m_SavePath);
		return;
	}

	Ref<StateMachine> stateMachine = BuildStateMachine();
	if (StateMachineSerializer::Serialize(m_SavePath, stateMachine.get()))
		m_History.MarkSaved();
	else
		ENGINE_ERROR("Failed to save state machine {0}", m_SavePath);

	WebProject::Sync();
}

void StateMachineView::SaveAs()
{
	std::optional<std::wstring> dialogPath = FileDialog::SaveAs(L"Save As...", { {L"State Machine (.statemachine)", L"*.statemachine"} });

	if (dialogPath)
	{
		std::filesystem::path newPath = dialogPath.value();
		if (!newPath.has_extension())
			newPath.replace_extension(".statemachine");
		if (!FollowSaveAs(newPath))
			return;

		m_SavePath = std::filesystem::absolute(newPath);
		Save();
	}
}

bool StateMachineView::NeedsSaving()
{
	return IsDirty();
}

/* ------------------------------------------------------------------------------------------------------------------ */

void StateMachineView::Undo(int asteps)
{
	while (CanUndo() && asteps-- > 0)
		RestoreState(*m_History.Undo());
}

void StateMachineView::Redo(int asteps)
{
	while (CanRedo() && asteps-- > 0)
		RestoreState(*m_History.Redo());
}

bool StateMachineView::CanUndo() const
{
	return m_History.CanUndo();
}

bool StateMachineView::CanRedo() const
{
	return m_History.CanRedo();
}

void StateMachineView::Commit(const EditorState& before)
{
	m_History.Commit(before, m_State);
}

void StateMachineView::RestoreState(const EditorState& state)
{
	m_State = state;
	m_EditBefore.reset();
	m_RenamingNodeId = 0;
	m_BlackboardEditor.CancelRename();
	m_ClearSelection = true;
	for (const Node& node : m_State.nodes)
		m_PendingPositions.push_back(node.id);
}

/* ------------------------------------------------------------------------------------------------------------------ */

void StateMachineView::BuildGraph(Ref<StateMachine> stateMachine)
{
	m_State = EditorState();

	Vector2f entryPosition = stateMachine->GetEditorPosition();
	Node& entry = m_State.nodes.emplace_back();
	entry.id = GetNextId();
	entry.outputPinId = GetNextId();
	entry.isEntry = true;
	entry.position = ImVec2(entryPosition.x, entryPosition.y);
	int entryId = entry.id;
	m_PendingPositions.push_back(entryId);

	Vector2f anyStatePosition = stateMachine->GetAnyStateEditorPosition();
	Node& anyState = m_State.nodes.emplace_back();
	anyState.id = GetNextId();
	anyState.outputPinId = GetNextId();
	anyState.isAnyState = true;
	anyState.position = ImVec2(anyStatePosition.x, anyStatePosition.y);
	m_PendingPositions.push_back(anyState.id);

	std::unordered_map<std::string, int> ids;
	ids[StateMachine::c_AnyState] = anyState.id;
	for (const Ref<State>& state : stateMachine->GetStates())
	{
		Vector2f position = state->GetEditorPosition();
		Node* node = SpawnState(ImVec2(position.x, position.y), state->GetName());
		if (Ref<LuaState> luaState = std::dynamic_pointer_cast<LuaState>(state))
			node->scriptPath = luaState->GetScriptPath();
		ids[node->name] = node->id;
	}

	for (const StateMachine::Transition& transition : stateMachine->GetTransitions())
	{
		auto from = ids.find(transition.from);
		auto to = ids.find(transition.to);
		if (from != ids.end() && to != ids.end() && from->second != to->second && transition.to != StateMachine::c_AnyState)
			AddLink(from->second, to->second).conditions = transition.conditions;
	}

	const BehaviourTree::Blackboard& blackboard = *stateMachine->GetBlackboard();
	auto addEntry = [&](const std::string& key, BlackboardType type) -> BlackboardEntry&
		{
			BlackboardEntry& entry = m_State.blackboard.emplace_back();
			entry.key = key;
			entry.type = type;
			return entry;
		};
	for (const auto& [key, value] : blackboard.getBools())
		addEntry(key, BlackboardType::Bool).boolValue = value;
	for (const auto& [key, value] : blackboard.getInts())
		addEntry(key, BlackboardType::Int).intValue = value;
	for (const auto& [key, value] : blackboard.getFloats())
		addEntry(key, BlackboardType::Float).numberValue = value;
	for (const auto& [key, value] : blackboard.getDoubles())
		addEntry(key, BlackboardType::Double).numberValue = value;
	for (const auto& [key, value] : blackboard.getStrings())
		addEntry(key, BlackboardType::String).stringValue = value;
	for (const auto& [key, value] : blackboard.getVector2s())
		addEntry(key, BlackboardType::Vec2).vectorValue = Vector3f(value.x, value.y, 0.0f);
	for (const auto& [key, value] : blackboard.getVector3s())
		addEntry(key, BlackboardType::Vec3).vectorValue = value;
	for (BlackboardEntry& blackboardEntry : m_State.blackboard)
		blackboardEntry.trigger = blackboardEntry.type == BlackboardType::Bool && stateMachine->GetTriggers().count(blackboardEntry.key) > 0;
	std::sort(m_State.blackboard.begin(), m_State.blackboard.end(), [](const BlackboardEntry& a, const BlackboardEntry& b) { return a.key < b.key; });

	if (auto initial = ids.find(stateMachine->GetInitialState()); initial != ids.end())
		AddLink(entryId, initial->second);

	// Hand written files may leave out positions, leaving every node at the origin
	bool hasLayout = std::any_of(m_State.nodes.begin(), m_State.nodes.end(), [](const Node& node) { return !node.isAnyState && (node.position.x != 0.0f || node.position.y != 0.0f); });
	if (!hasLayout)
		AutoLayout();
}

void StateMachineView::AutoLayout()
{
	// Columns by how many transitions each state is from the entry, unreachable states in a column at the end
	std::unordered_map<int, int> depths;
	std::vector<int> queue;
	if (Node* entry = GetEntry())
	{
		depths[entry->id] = 0;
		queue.push_back(entry->id);
	}
	if (const Node* anyState = GetAnyState())
	{
		depths[anyState->id] = 0;
		queue.push_back(anyState->id);
	}

	for (size_t i = 0; i < queue.size(); ++i)
	{
		int nodeId = queue[i];
		for (const Link& link : m_State.links)
		{
			if (link.fromId == nodeId && depths.find(link.toId) == depths.end())
			{
				depths[link.toId] = depths[nodeId] + 1;
				queue.push_back(link.toId);
			}
		}
	}

	int maxDepth = 0;
	for (const auto& [id, depth] : depths)
		maxDepth = std::max(maxDepth, depth);

	std::unordered_map<int, int> rows;
	for (Node& node : m_State.nodes)
	{
		auto found = depths.find(node.id);
		int depth = found != depths.end() ? found->second : maxDepth + 1;
		int row = rows[depth]++;
		node.position = ImVec2(depth * c_LayoutSpacingX, row * c_LayoutSpacingY);
		m_PendingPositions.push_back(node.id);
	}

	m_NavigateToContent = true;
}

Ref<StateMachine> StateMachineView::BuildStateMachine() const
{
	Ref<StateMachine> stateMachine = CreateRef<StateMachine>();

	for (const Node& node : m_State.nodes)
	{
		if (node.isEntry)
		{
			stateMachine->SetEditorPosition(Vector2f(node.position.x, node.position.y));
			continue;
		}
		if (node.isAnyState)
		{
			stateMachine->SetAnyStateEditorPosition(Vector2f(node.position.x, node.position.y));
			continue;
		}

		Ref<LuaState> state = CreateRef<LuaState>(node.name, node.scriptPath);
		state->SetEditorPosition(Vector2f(node.position.x, node.position.y));
		stateMachine->AddState(state);
	}

	for (const Link& link : m_State.links)
	{
		const Node* from = FindNode(link.fromId);
		const Node* to = FindNode(link.toId);
		if (from && to && !from->isEntry)
			stateMachine->AddTransition({ from->isAnyState ? std::string(StateMachine::c_AnyState) : from->name, to->name, link.conditions });
	}

	BehaviourTree::Blackboard& blackboard = *stateMachine->GetBlackboard();
	std::set<std::string> triggers;
	for (const BlackboardEntry& entry : m_State.blackboard)
	{
		switch (entry.type)
		{
		case BlackboardType::Bool:		blackboard.setBool(entry.key, entry.boolValue); break;
		case BlackboardType::Int:		blackboard.setInt(entry.key, entry.intValue); break;
		case BlackboardType::Float:		blackboard.setFloat(entry.key, (float)entry.numberValue); break;
		case BlackboardType::Double:	blackboard.setDouble(entry.key, entry.numberValue); break;
		case BlackboardType::String:	blackboard.setString(entry.key, entry.stringValue); break;
		case BlackboardType::Vec2:		blackboard.setVector2(entry.key, Vector2f(entry.vectorValue.x, entry.vectorValue.y)); break;
		case BlackboardType::Vec3:		blackboard.setVector3(entry.key, entry.vectorValue); break;
		}
		if (entry.type == BlackboardType::Bool && entry.trigger)
			triggers.insert(entry.key);
	}
	stateMachine->SetTriggers(triggers);

	if (const Node* initial = GetInitialState())
		stateMachine->SetInitialState(initial->name);

	return stateMachine;
}

void StateMachineView::OnReferenceRenamed(const std::filesystem::path& oldPath, const std::filesystem::path& newPath)
{
	const std::filesystem::path& projectDirectory = Application::GetOpenDocumentDirectory();
	if (std::optional<std::filesystem::path> renamed = FileUtils::RenamedPath(m_SavePath, oldPath, newPath, projectDirectory))
		m_SavePath = *renamed;
	if (std::optional<std::filesystem::path> renamed = FileUtils::RenamedPath(m_NewerFormatPath, oldPath, newPath, projectDirectory))
		m_NewerFormatPath = *renamed;

	// In the open edit and every undo step too
	auto renameScripts = [&](EditorState& state)
		{
			for (Node& node : state.nodes)
			{
				if (std::optional<std::filesystem::path> renamed = FileUtils::RenamedPath(node.scriptPath, oldPath, newPath, projectDirectory))
					node.scriptPath = *renamed;
			}
		};
	renameScripts(m_State);
	if (m_EditBefore)
		renameScripts(*m_EditBefore);
	m_History.ForEachState(renameScripts);
}
