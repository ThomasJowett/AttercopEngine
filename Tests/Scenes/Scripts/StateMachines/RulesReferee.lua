-- Drives the transition rules test one step per frame. This script updates before the state machines each frame, so
-- a value set in one step is acted on by the machine in that frame, and seen by the next step. The states run
-- Rules/Count.lua or Rules/Chain.lua, which record what happened in each machine's blackboard.

local Machines = { "Compare", "Priority", "Trigger", "Time", "AnyState", "Manual", "ManualCopy", "Chain", "BrokenChain" }

local machines = {}
local blackboards = {}
local steps = {}
local step = 1
local frame = 0
local finished = false

-- Each function runs on a frame of its own; one that returns false runs again on the next frame
local function Then(fn)
	table.insert(steps, fn)
end

local function State(name)
	return machines[name]:GetCurrentStateName()
end

local function ExpectState(name, expected, message)
	Test.Equal(State(name), expected, name .. ": " .. message)
end

local function Count(name, key)
	return blackboards[name]:GetInt(key)
end

-- ------------------------------------------------------------------------------------------------------------------
-- Starting states, and changes from OnStateEntry along the arrows and off them

Then(function()
	Test.Equal(State("Manual"), "", "Manual: no state before the first update")
end)

Then(function()
	ExpectState("Compare", "Idle", "started in its initial state")
	ExpectState("Time", "Wait", "started in its initial state")

	ExpectState("Chain", "End", "changed from OnStateEntry twice along its arrows")
	Test.Equal(blackboards["Chain"]:GetBool("StartChanged"), true, "Chain: ChangeState from Start to Middle succeeded")
	Test.Equal(blackboards["Chain"]:GetBool("MiddleChanged"), true, "Chain: ChangeState from Middle to End succeeded")
	Test.Equal(machines["Chain"]:GetPreviousStateName(), "Middle", "Chain: came to End from Middle")

	ExpectState("BrokenChain", "Middle", "stopped where no arrow goes on")
	Test.Equal(blackboards["BrokenChain"]:GetBool("StartChanged"), true, "BrokenChain: ChangeState from Start to Middle succeeded")
	Test.Equal(blackboards["BrokenChain"]:GetBool("MiddleChanged"), false, "BrokenChain: ChangeState from Middle to End, with no arrow, failed")
	Test.Equal(Count("BrokenChain", "EndEntries"), 0, "BrokenChain: never entered End")
end)

-- ------------------------------------------------------------------------------------------------------------------
-- Compare conditions: each case's arrow also needs Case to be its number, so only one is tested at a time

local CompareCases = {
	{ label = "IntValue Equal 5", set = "SetInt", key = "IntValue", pass = 5, fail = 4 },
	{ label = "IntValue NotEqual 5", set = "SetInt", key = "IntValue", pass = 4, fail = 5 },
	{ label = "IntValue Less 5", set = "SetInt", key = "IntValue", pass = 4, fail = 5 },
	{ label = "IntValue LessOrEqual 5", set = "SetInt", key = "IntValue", pass = 5, fail = 6 },
	{ label = "IntValue Greater 5", set = "SetInt", key = "IntValue", pass = 6, fail = 5 },
	{ label = "IntValue GreaterOrEqual 5", set = "SetInt", key = "IntValue", pass = 5, fail = 4 },
	{ label = "FloatValue Equal 0.5", set = "SetFloat", key = "FloatValue", pass = 0.5, fail = 0.25 },
	{ label = "FloatValue NotEqual 0.5", set = "SetFloat", key = "FloatValue", pass = 0.25, fail = 0.5 },
	{ label = "FloatValue Less 0.5", set = "SetFloat", key = "FloatValue", pass = 0.25, fail = 0.5 },
	{ label = "FloatValue LessOrEqual 0.5", set = "SetFloat", key = "FloatValue", pass = 0.5, fail = 0.75 },
	{ label = "FloatValue Greater 0.5", set = "SetFloat", key = "FloatValue", pass = 0.75, fail = 0.5 },
	{ label = "FloatValue GreaterOrEqual 0.5", set = "SetFloat", key = "FloatValue", pass = 0.5, fail = 0.25 },
	{ label = "DoubleValue Equal 0.5", set = "SetDouble", key = "DoubleValue", pass = 0.5, fail = 0.25 },
	{ label = "DoubleValue NotEqual 0.5", set = "SetDouble", key = "DoubleValue", pass = 0.25, fail = 0.5 },
	{ label = "DoubleValue Less 0.5", set = "SetDouble", key = "DoubleValue", pass = 0.25, fail = 0.5 },
	{ label = "DoubleValue LessOrEqual 0.5", set = "SetDouble", key = "DoubleValue", pass = 0.5, fail = 0.75 },
	{ label = "DoubleValue Greater 0.5", set = "SetDouble", key = "DoubleValue", pass = 0.75, fail = 0.5 },
	{ label = "DoubleValue GreaterOrEqual 0.5", set = "SetDouble", key = "DoubleValue", pass = 0.5, fail = 0.25 },
	-- A float set from Lua compares equal to the same number written in the file
	{ label = "FloatValue LessOrEqual 0.1", set = "SetFloat", key = "FloatValue", pass = 0.1, fail = 0.2 },
	{ label = "FloatValue Greater 0.1", set = "SetFloat", key = "FloatValue", pass = 0.2, fail = 0.1 },
	{ label = "BoolValue Equal true", set = "SetBool", key = "BoolValue", pass = true, fail = false },
	{ label = "BoolValue NotEqual true", set = "SetBool", key = "BoolValue", pass = false, fail = true },
	{ label = "StringValue Equal 'go'", set = "SetString", key = "StringValue", pass = "go", fail = "stop" },
	{ label = "StringValue NotEqual 'go'", set = "SetString", key = "StringValue", pass = "stop", fail = "go" },
	{ label = "Vec2Value Equal (1, 2)", set = "SetVec2", key = "Vec2Value", pass = Vec2.new(1, 2), fail = Vec2.new(1, 3) },
	{ label = "Vec2Value NotEqual (1, 2)", set = "SetVec2", key = "Vec2Value", pass = Vec2.new(1, 3), fail = Vec2.new(1, 2) },
	{ label = "Vec3Value Equal (1, 2, 3)", set = "SetVec3", key = "Vec3Value", pass = Vec3.new(1, 2, 3), fail = Vec3.new(1, 2, 4) },
	{ label = "Vec3Value NotEqual (1, 2, 3)", set = "SetVec3", key = "Vec3Value", pass = Vec3.new(1, 2, 4), fail = Vec3.new(1, 2, 3) },
	-- Keys that aren't in the blackboard read as 0, false or empty
	{ label = "MissingInt Equal 0, missing", passes = true },
	{ label = "MissingFloat Greater 0, missing", passes = false },
	{ label = "MissingString Equal '', missing", passes = true },
	{ label = "MissingBool Equal true, missing", passes = false },
}

local function CompareCase(number, case, value, passes)
	Then(function()
		ExpectState("Compare", "Idle", "back in Idle before " .. case.label)
		blackboards["Compare"]:SetInt("Case", number)
		if case.set then
			blackboards["Compare"][case.set](blackboards["Compare"], case.key, value)
		end
	end)
	Then(function()
		local outcome = passes and "passed" or "didn't pass"
		ExpectState("Compare", passes and "Passed" or "Idle", case.label .. " with " .. tostring(value) .. " " .. outcome)
		blackboards["Compare"]:SetInt("Case", 0)
	end)
end

for number, case in ipairs(CompareCases) do
	if case.set then
		CompareCase(number, case, case.pass, true)
		CompareCase(number, case, case.fail, false)
	else
		CompareCase(number, case, nil, case.passes)
	end
end

-- ------------------------------------------------------------------------------------------------------------------
-- Priority: Idle's arrows to First and Second both pass and the first wins; First's arrow to Third also passes at
-- once, but only one transition fires per frame

Then(function()
	ExpectState("Priority", "Idle", "waits while nothing passes")
	blackboards["Priority"]:SetBool("Go", true)
end)

Then(function()
	ExpectState("Priority", "First", "took its first arrow that passed")
end)

Then(function()
	ExpectState("Priority", "Third", "took First's arrow on the next frame")
	Test.Equal(Count("Priority", "FirstUpdates"), 1, "Priority: First got one update before its arrow fired")
	Test.Equal(Count("Priority", "SecondEntries"), 0, "Priority: never entered Second")
end)

-- ------------------------------------------------------------------------------------------------------------------
-- Triggers: fire their arrow once and are cleared, are forgotten when set in a state that doesn't test them, and a
-- plain Bool tested as a trigger is cleared only by its arrow firing

Then(function()
	ExpectState("Trigger", "Idle", "starts in Idle")
	Test.Equal(machines["Trigger"]:SetTrigger("Busy"), false, "Trigger: SetTrigger on a Bool that isn't a trigger fails")
	Test.Equal(machines["Trigger"]:SetTrigger("Nope"), false, "Trigger: SetTrigger on a missing key fails")
	Test.Equal(blackboards["Trigger"]:GetBool("Busy"), false, "Trigger: a failed SetTrigger sets nothing")
	Test.Expect(machines["Trigger"]:SetTrigger("Attack"), "Trigger: SetTrigger(\"Attack\") succeeded")
end)

Then(function()
	ExpectState("Trigger", "Attack", "fired the trigger's arrow")
	Test.Equal(blackboards["Trigger"]:GetBool("Attack"), false, "Trigger: the trigger was cleared")
end)

Then(function()
	ExpectState("Trigger", "Idle", "came back from Attack")
end)

Then(function()
	ExpectState("Trigger", "Idle", "stayed in Idle")
	Test.Equal(Count("Trigger", "AttackEntries"), 1, "Trigger: one SetTrigger fired its arrow once")
	blackboards["Trigger"]:SetBool("Busy", true)
end)

Then(function()
	ExpectState("Trigger", "Busy", "is busy")
	Test.Expect(machines["Trigger"]:SetTrigger("Attack"), "Trigger: SetTrigger while Busy succeeded")
end)

Then(function()
	Test.Equal(blackboards["Trigger"]:GetBool("Attack"), false, "Trigger: a trigger nothing tested was cleared at the end of the frame")
	blackboards["Trigger"]:SetBool("Busy", false)
end)

Then(function()
	ExpectState("Trigger", "Idle", "came back from Busy")
end)

Then(function()
	ExpectState("Trigger", "Idle", "stayed in Idle")
	Test.Equal(Count("Trigger", "AttackEntries"), 1, "Trigger: the trigger set while Busy was forgotten")
	blackboards["Trigger"]:SetBool("Kick", true)
end)

Then(function()
	ExpectState("Trigger", "Kicked", "fired the arrow testing Kick")
	Test.Equal(blackboards["Trigger"]:GetBool("Kick"), false, "Trigger: Kick was cleared by its arrow firing")
end)

Then(function()
	ExpectState("Trigger", "Idle", "came back from Kicked")
	blackboards["Trigger"]:SetBool("Busy", true)
end)

Then(function()
	ExpectState("Trigger", "Busy", "is busy again")
	Test.Equal(Count("Trigger", "KickedEntries"), 1, "Trigger: Kick fired its arrow once")
	blackboards["Trigger"]:SetBool("Kick", true)
end)

Then(function()
	Test.Equal(blackboards["Trigger"]:GetBool("Kick"), true, "Trigger: a Bool that isn't a trigger isn't cleared at the end of the frame")
	blackboards["Trigger"]:SetBool("Kick", false)
	blackboards["Trigger"]:SetBool("Busy", false)
end)

-- ------------------------------------------------------------------------------------------------------------------
-- Any State: its arrows fire from several states, before the state's own, and never into the active state; a manual
-- one lets ChangeState go there from anywhere

Then(function()
	ExpectState("AnyState", "A", "starts in A")
	blackboards["AnyState"]:SetBool("GoB", true)
	Test.Expect(machines["AnyState"]:SetTrigger("Hit"), "AnyState: SetTrigger(\"Hit\") succeeded")
end)

Then(function()
	ExpectState("AnyState", "Hurt", "took the Any State arrow before A's own")
	Test.Equal(Count("AnyState", "BEntries"), 0, "AnyState: never entered B")
	blackboards["AnyState"]:SetBool("GoB", false)
	machines["AnyState"]:SetTrigger("Hit")
end)

Then(function()
	ExpectState("AnyState", "Hurt", "is still hurt")
	Test.Equal(Count("AnyState", "HurtEntries"), 1, "AnyState: Hit while Hurt didn't enter Hurt again")
	Test.Equal(Count("AnyState", "HurtExits"), 0, "AnyState: never left Hurt")
	blackboards["AnyState"]:SetBool("Recover", true)
end)

Then(function()
	ExpectState("AnyState", "A", "recovered")
	blackboards["AnyState"]:SetBool("Recover", false)
	blackboards["AnyState"]:SetBool("GoB", true)
end)

Then(function()
	ExpectState("AnyState", "B", "took A's arrow")
	blackboards["AnyState"]:SetBool("GoB", false)
	machines["AnyState"]:SetTrigger("Hit")
end)

Then(function()
	ExpectState("AnyState", "Hurt", "took the Any State arrow from B too")
	Test.Equal(Count("AnyState", "HurtEntries"), 2, "AnyState: entered Hurt from A and from B")
	blackboards["AnyState"]:SetBool("Recover", true)
end)

Then(function()
	ExpectState("AnyState", "A", "recovered again")
	blackboards["AnyState"]:SetBool("Recover", false)
	Test.Expect(machines["AnyState"]:ChangeState("Spawn"), "AnyState: ChangeState along a manual Any State arrow succeeded")
	ExpectState("AnyState", "Spawn", "changed straight away")
end)

Then(function()
	ExpectState("AnyState", "Spawn", "a manual Any State arrow never fires on its own")
	blackboards["AnyState"]:SetInt("Health", 0)
end)

Then(function()
	ExpectState("AnyState", "Dead", "took the Any State arrow testing Health")
end)

Then(function()
	ExpectState("AnyState", "Dead", "stayed dead")
	Test.Equal(Count("AnyState", "DeadEntries"), 1, "AnyState: never entered Dead again while its arrow kept passing")
	Test.Equal(Count("AnyState", "DeadExits"), 0, "AnyState: never left Dead")
	Test.Equal(machines["AnyState"]:ChangeState("A"), false, "AnyState: ChangeState from Dead to A, with no arrow, failed")
	ExpectState("AnyState", "Dead", "a failed ChangeState left the state alone")
end)

-- ------------------------------------------------------------------------------------------------------------------
-- Manual arrows: never fire on their own, and ChangeState only follows drawn ones

for frame = 1, 3 do
	Then(function()
		ExpectState("Manual", "Idle", "a manual arrow didn't fire on its own (frame " .. frame .. ")")
	end)
end

Then(function()
	local manual = machines["Manual"]
	Test.Equal(manual:ChangeState("Far"), false, "Manual: ChangeState from Idle to Far, with no arrow, failed")
	ExpectState("Manual", "Idle", "a failed ChangeState left the state alone")
	Test.Equal(Count("Manual", "FarEntries"), 0, "Manual: never entered Far")
	Test.Equal(manual:ChangeState("Missing"), false, "Manual: ChangeState to a state that doesn't exist failed")

	Test.Expect(manual:ChangeState("Other"), "Manual: ChangeState from Idle to Other along its arrow succeeded")
	ExpectState("Manual", "Other", "changed straight away")
	Test.Equal(manual:GetPreviousStateName(), "Idle", "Manual: came from Idle")
	Test.Expect(manual:ChangeState("Idle"), "Manual: ChangeState back along the other arrow succeeded")
	Test.Expect(manual:ChangeState("Idle"), "Manual: ChangeState to the active state succeeded")
	Test.Equal(Count("Manual", "IdleEntries"), 2, "Manual: changing to the active state didn't enter it again")

	-- Each entity has its own copy of the machine and its blackboard
	ExpectState("ManualCopy", "Idle", "didn't follow the other entity's changes")
	blackboards["Manual"]:SetInt("Score", 99)
	Test.Equal(blackboards["ManualCopy"]:GetInt("Score"), 7, "ManualCopy: has its own blackboard, with the file's starting value")
end)

-- ------------------------------------------------------------------------------------------------------------------
-- Time in state: Wait lasts 0.5 seconds and Done 0.25, round and round; watched every frame, and the last step waits
-- for two full visits to Wait

local waitVisits = 0
local lastTimeState

local function WatchTime()
	local current = State("Time")
	if lastTimeState == "Wait" and current == "Done" then
		waitVisits = waitVisits + 1
		local time = blackboards["Time"]:GetFloat("WaitTime")
		Test.Expect(time >= 0.5 - 0.0001 and time < 0.5 + 0.015, "Time: Wait lasted " .. string.format("%.3f", time) .. "s, expected 0.5s")
	elseif lastTimeState == "Done" and current == "Wait" then
		local time = blackboards["Time"]:GetFloat("DoneTime")
		Test.Expect(time >= 0.25 - 0.0001 and time < 0.25 + 0.015, "Time: Done lasted " .. string.format("%.3f", time) .. "s, expected 0.25s")
	end
	lastTimeState = current
end

Then(function()
	return waitVisits >= 2
end)

-- ------------------------------------------------------------------------------------------------------------------

function OnCreate()
	for _, name in ipairs(Machines) do
		machines[name] = CurrentScene:FindEntity(name):GetStateMachineComponent()
		blackboards[name] = machines[name]:GetBlackboard()
	end
end

function OnUpdate(deltaTime)
	if finished then
		return
	end

	frame = frame + 1
	if frame > 1 then
		WatchTime()
	end

	if steps[step]() ~= false then
		step = step + 1
	end

	if step > #steps then
		finished = true
		Test.Pass("StateMachineRules: checked " .. #steps .. " steps")
	elseif frame > 1000 then
		finished = true
		Test.Fail("StateMachineRules: timed out at step " .. step)
	end
end
