#pragma once

#include <cstddef>
#include <optional>
#include <vector>

// Undo stack of whole-document snapshots for an asset viewer, apart from the scene's history
template<typename State>
class SnapshotHistory
{
public:
	// One step from before to after; drops the redo tail
	void Commit(const State& before, const State& after)
	{
		m_Steps.erase(m_Steps.begin() + (std::ptrdiff_t)m_Position, m_Steps.end());
		// A save in the dropped tail can't be reached again
		if (m_Saved && *m_Saved > m_Position)
			m_Saved.reset();
		m_Steps.push_back({ before, after });
		m_Position = m_Steps.size();
	}

	// The state to apply, or nullptr if there's nothing to undo
	const State* Undo()
	{
		return CanUndo() ? &m_Steps[--m_Position].before : nullptr;
	}

	// The state to apply, or nullptr if there's nothing to redo
	const State* Redo()
	{
		return CanRedo() ? &m_Steps[m_Position++].after : nullptr;
	}

	bool CanUndo() const { return m_Position > 0; }
	bool CanRedo() const { return m_Position < m_Steps.size(); }

	// Opens an edit that lasts several frames, keeping the first before
	void BeginEdit(const State& before)
	{
		if (!m_EditBefore)
			m_EditBefore = before;
	}
	bool IsEditing() const { return m_EditBefore.has_value(); }

	// Commits the open edit unless after equals its before; true if a step was added
	bool EndEdit(const State& after)
	{
		if (!m_EditBefore)
			return false;
		std::optional<State> before = std::move(m_EditBefore);
		m_EditBefore.reset();
		if (*before == after)
			return false;
		Commit(*before, after);
		return true;
	}

	// The position differs from the last save
	bool IsDirty() const { return !m_Saved || *m_Saved != m_Position; }
	void MarkSaved() { m_Saved = m_Position; }

	// Calls rewrite on every stored state, the open edit's included, such as to follow a renamed file
	template<typename Rewrite>
	void ForEachState(Rewrite rewrite)
	{
		for (Step& step : m_Steps)
		{
			rewrite(step.before);
			rewrite(step.after);
		}
		if (m_EditBefore)
			rewrite(*m_EditBefore);
	}

	size_t GetStepCount() const { return m_Steps.size(); }
	// Steps that are done, the rest can be redone
	size_t GetPosition() const { return m_Position; }

private:
	struct Step
	{
		State before;
		State after;
	};

	std::vector<Step> m_Steps;
	size_t m_Position = 0;
	// nullopt once the saved position was dropped
	std::optional<size_t> m_Saved = 0;
	std::optional<State> m_EditBefore;
};

// A viewer's history that also keeps the document's current state, the before of its next edit
template<typename State>
class DocumentHistory : public SnapshotHistory<State>
{
public:
	using Base = SnapshotHistory<State>;

	// The document as loaded or saved
	void Reset(const State& current) { m_Current = current; }
	const State& GetCurrent() const { return m_Current; }

	// The document has just changed; the step stays open until Close
	void Changed() { Base::BeginEdit(m_Current); }
	// Commits the open edit with the document as it is now
	void Close(const State& now)
	{
		if (Base::IsEditing())
			Base::EndEdit(now);
		m_Current = now;
	}

	// The state to apply, or nullptr if there's nothing to undo
	const State* Undo() { return Apply(Base::Undo()); }
	const State* Redo() { return Apply(Base::Redo()); }

	// Unsaved changes, an open edit included
	bool IsDirty() const { return Base::IsDirty() || Base::IsEditing(); }

	// Every stored state and the current one
	template<typename Rewrite>
	void ForEachState(Rewrite rewrite)
	{
		Base::ForEachState(rewrite);
		rewrite(m_Current);
	}

private:
	const State* Apply(const State* state)
	{
		if (state)
			m_Current = *state;
		return state;
	}

	State m_Current{};
};
