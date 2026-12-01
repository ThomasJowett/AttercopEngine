-- Changes on entry to the state named by the blackboard's <State>Next, and records whether ChangeState succeeded
function OnStateEntry()
	local name = StateMachine.GetCurrentStateName()
	Blackboard:SetInt(name .. "Entries", Blackboard:GetInt(name .. "Entries") + 1)
	local nextState = Blackboard:GetString(name .. "Next")
	if nextState ~= "" then
		Blackboard:SetBool(name .. "Changed", StateMachine.ChangeState(nextState))
	end
end
