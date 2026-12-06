#include "vendor/doctest.h"
#include "TestHelpers.h"

#include "AI/StateMachine.h"
#include "AI/StateMachineSerializer.h"

#include "TinyXml2/tinyxml2.h"
#include "Core/core.h"

#include <string>
#include <vector>
#include <cstdint>
#include <set>

namespace StateMachineTests
{
	// Every condition type, triggers, Any State and a state whose transitions aren't in the order they were drawn
	const char* k_Format2 = R"xml(<StateMachine FormatVersion="2" InitialState="Idle">
    <Blackboard>
        <Bool Key="Attack" Value="false" Trigger="true"/>
        <Bool Key="Grounded" Value="true"/>
        <Int Key="Health" Value="100"/>
        <Float Key="Speed" Value="0.1"/>
        <Double Key="Stamina" Value="2.5"/>
        <String Key="Weapon" Value="Sword"/>
        <Vec2 Key="Facing" X="1" Y="0"/>
        <Vec3 Key="Target" X="1" Y="2" Z="3"/>
    </Blackboard>
    <Entry x="0" y="0"/>
    <AnyState x="0" y="200"/>
    <State Name="Idle" x="200" y="0"/>
    <State Name="Walk" x="440" y="0"/>
    <State Name="Attack" x="440" y="160"/>
    <State Name="Dead" x="200" y="300"/>
    <Transition From="Idle" To="Attack">
        <Trigger Key="Attack"/>
    </Transition>
    <Transition From="Idle" To="Walk">
        <Compare Key="Speed" Type="Float" Op="Greater" Value="0.1"/>
        <Compare Key="Grounded" Type="Bool" Op="Equal" Value="true"/>
    </Transition>
    <Transition From="Walk" To="Idle">
        <Compare Key="Speed" Type="Float" Op="LessOrEqual" Value="0.1"/>
    </Transition>
    <Transition From="Walk" To="Attack">
        <Compare Key="Stamina" Type="Double" Op="GreaterOrEqual" Value="0.5"/>
        <Compare Key="Weapon" Type="String" Op="NotEqual" Value="None"/>
        <Compare Key="Facing" Type="Vec2" Op="Equal">
            <Vector X="1" Y="0"/>
        </Compare>
        <Compare Key="Target" Type="Vec3" Op="NotEqual">
            <Vector X="0" Y="0" Z="0"/>
        </Compare>
    </Transition>
    <Transition From="Attack" To="Idle">
        <TimeInState Min="0.75"/>
    </Transition>
    <Transition From="Attack" To="Walk"/>
    <Transition From="AnyState" To="Dead">
        <Compare Key="Health" Type="Int" Op="LessOrEqual" Value="0"/>
        <Compare Key="Health" Type="Int" Op="Less" Value="1"/>
    </Transition>
    <Transition From="AnyState" To="Idle"/>
</StateMachine>
)xml";

	Ref<StateMachine> Load(const std::string& text, const char* name = "Test.statemachine")
	{
		return StateMachineSerializer::Deserialize(name, std::vector<uint8_t>(text.begin(), text.end()));
	}

	std::string Printed(const std::string& xml)
	{
		tinyxml2::XMLDocument document;
		REQUIRE(document.Parse(xml.c_str()) == tinyxml2::XML_SUCCESS);
		tinyxml2::XMLPrinter printer;
		document.Print(&printer);
		return printer.CStr();
	}

	TEST_CASE("A format 2 state machine loads and saves unchanged")
	{
		WarningCapture warnings;
		Ref<StateMachine> stateMachine = Load(k_Format2);
		REQUIRE(stateMachine);
		CHECK(warnings.Text().empty());

		CHECK(StateMachineSerializer::SerializeToString(stateMachine.get()) == Printed(k_Format2));

		const std::vector<StateMachine::Transition>& transitions = stateMachine->GetTransitions();
		REQUIRE(transitions.size() == 8);
		CHECK(transitions[0].to == "Attack");
		CHECK(transitions[1].to == "Walk");
		CHECK(transitions[6].from == StateMachine::c_AnyState);
		CHECK(transitions[6].IsAutomatic());
		CHECK_FALSE(transitions[7].IsAutomatic());
		CHECK(stateMachine->GetTriggers() == std::set<std::string>{ "Attack" });
	}

	TEST_CASE("A condition reading a missing key passes or fails as the type's default, without adding the key")
	{
		Ref<StateMachine> stateMachine = Load(R"xml(<StateMachine FormatVersion="2" InitialState="A">
    <State Name="A"/>
    <State Name="B"/>
    <Transition From="A" To="B">
        <Compare Key="Missing" Type="Int" Op="Equal" Value="0"/>
        <Compare Key="AlsoMissing" Type="Bool" Op="NotEqual" Value="true"/>
    </Transition>
</StateMachine>)xml");
		REQUIRE(stateMachine);
		stateMachine->Update(0.01f);
		CHECK(stateMachine->GetCurrentStateName() == "B");
		CHECK_FALSE(stateMachine->GetBlackboard()->hasInt("Missing"));
		CHECK_FALSE(stateMachine->GetBlackboard()->hasBool("AlsoMissing"));
	}

	TEST_CASE("AnyState is reserved, and broken transitions and conditions are reported with the file and line")
	{
		WarningCapture errors;
		Ref<StateMachine> stateMachine = Load(R"xml(<StateMachine FormatVersion="2" InitialState="A">
<State Name="A"/>
<State Name="AnyState"/>
<Transition From="A" To="AnyState"/>
<Transition From="A" To="A"/>
<Transition From="Nowhere" To="A"/>
<Transition From="AnyState" To="A">
<Compare Key="Name" Type="String" Op="Less" Value="x"/>
<Compare Key="Speed" Type="Number" Op="Equal" Value="1"/>
<Compare Key="Speed" Type="Float" Op="Around" Value="1"/>
<Wait/>
<TimeInState Min="1"/>
</Transition>
</StateMachine>)xml", "Broken.statemachine");
		REQUIRE(stateMachine);

		CHECK(stateMachine->GetStates().size() == 1);
		REQUIRE(stateMachine->GetTransitions().size() == 1);
		CHECK(stateMachine->GetTransitions()[0].conditions.size() == 1);

		const std::string text = errors.Text();
		for (const char* expected : {
			"Broken.statemachine, line 3: 'AnyState' is reserved for the Any State node and can't name a state, skipped",
			"Broken.statemachine, line 4: A transition is to 'AnyState', which isn't a state, skipped",
			"Broken.statemachine, line 5: A transition is from 'A' to itself, skipped",
			"Broken.statemachine, line 6: A transition is from 'Nowhere', which isn't a state, skipped",
			"Broken.statemachine, line 8: <Compare> can't use Less on a String, only Equal and NotEqual, left out",
			"Broken.statemachine, line 9: <Compare> has an unknown Type \"Number\", left out",
			"Broken.statemachine, line 10: <Compare> has an unknown Op \"Around\", left out",
			"Broken.statemachine, line 11: Unknown condition <Wait>, left out" })
		{
			INFO(expected);
			CHECK(text.find(expected) != std::string::npos);
		}
	}

	TEST_CASE("ChangeState before the first update follows the initial state's arrows")
	{
		Ref<StateMachine> stateMachine = Load(R"xml(<StateMachine FormatVersion="2" InitialState="A">
    <State Name="A"/>
    <State Name="B"/>
    <State Name="C"/>
    <Transition From="A" To="B"/>
</StateMachine>)xml");
		REQUIRE(stateMachine);
		WarningCapture errors;
		CHECK_FALSE(stateMachine->ChangeState("C"));
		CHECK(stateMachine->GetCurrentStateName().empty());
		CHECK(stateMachine->ChangeState("B"));
		CHECK(stateMachine->GetCurrentStateName() == "B");
	}
}
