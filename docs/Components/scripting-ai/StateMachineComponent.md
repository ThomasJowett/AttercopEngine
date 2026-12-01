# State Machine

Runs a state machine on the entity, switching between named states driven by Lua scripts.

Each entity gets its own copy of the state machine, with its own current state and its own
blackboard. See [State Machines](../../state-machines.md) for how to build one.

A gameplay script drives the state machine by setting blackboard values and triggers, which the
transitions drawn in the state machine test:

```lua
local stateMachine = CurrentEntity:GetStateMachineComponent()
stateMachine:GetBlackboard():SetFloat("Speed", speed)
if Input.IsKeyPressed(' ') then
    stateMachine:SetTrigger("Attack")
end
```

`ChangeState` only follows an arrow drawn from the current state or from Any State; anywhere else
it logs an error and returns `false`.

## Scene file

Saved as a `<StateMachine>` element inside the entity's `<Entity>` element. Attributes that are left out keep their default. See [Scene Files](../../scene-files.md) for how values like vectors, colours and file paths are written.

```xml
<StateMachine Filepath="AI/Player.statemachine"/>
```

| Name | Where | Type | Default |
| --- | --- | --- | --- |
| `Filepath` | attribute: project-relative path | path to a `.statemachine` | none |

## State machine file

The `.statemachine` file itself holds the states, the transitions and their conditions, and the
blackboard's starting values:

```xml
<StateMachine FormatVersion="2" InitialState="Idle">
    <Blackboard>
        <Bool Key="Attack" Value="false" Trigger="true"/>
        <Float Key="Speed" Value="0"/>
    </Blackboard>
    <Entry x="0" y="0"/>
    <AnyState x="0" y="120"/>
    <State Name="Idle" Filepath="Scripts/Player/Idle.lua" x="200" y="0"/>
    <State Name="Walk" Filepath="Scripts/Player/Walk.lua" x="440" y="0"/>
    <State Name="Attack" Filepath="Scripts/Player/Attack.lua" x="440" y="160"/>
    <Transition From="Idle" To="Walk">
        <Compare Key="Speed" Type="Float" Op="Greater" Value="0.1"/>
    </Transition>
    <Transition From="Walk" To="Idle">
        <Compare Key="Speed" Type="Float" Op="LessOrEqual" Value="0.1"/>
    </Transition>
    <Transition From="AnyState" To="Attack">
        <Trigger Key="Attack"/>
    </Transition>
    <Transition From="Attack" To="Idle">
        <TimeInState Min="0.5"/>
    </Transition>
</StateMachine>
```

See [the file format](../../state-machines.md#file-format) for every element.

--8<-- "LuaAPI/_fragments/StateMachineComponent.md"
