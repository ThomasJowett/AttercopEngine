-- Shared by the rules test's states: counts each state's entries, updates and exits, and times its current visit, in
-- the machine's blackboard for the referee to read
local name

function OnStateEntry()
	name = StateMachine.GetCurrentStateName()
	Blackboard:SetInt(name .. "Entries", Blackboard:GetInt(name .. "Entries") + 1)
	Blackboard:SetInt(name .. "Updates", 0)
	Blackboard:SetFloat(name .. "Time", 0)
end

function OnStateUpdate(deltaTime)
	Blackboard:SetInt(name .. "Updates", Blackboard:GetInt(name .. "Updates") + 1)
	Blackboard:SetFloat(name .. "Time", Blackboard:GetFloat(name .. "Time") + deltaTime)
end

function OnStateExit()
	Blackboard:SetInt(name .. "Exits", Blackboard:GetInt(name .. "Exits") + 1)
end
