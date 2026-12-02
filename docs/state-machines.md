# State Machines

A state machine gives an entity a set of named states - Idle, Walk, Attack, Hurt - and keeps it
in exactly one of them at a time. Each state is a Lua script, and the arrows between states are
**transitions**: rules that test values on the state machine's **blackboard** and change state when
they pass. State machines are `.statemachine` files edited visually in the Editor, and any entity
with a `State Machine` component runs one while the game is playing.

The graph is the source of truth: gameplay scripts set values ("moving at speed 3", "attack
pressed"), the arrows decide which state follows, and state scripts play animations and do the
per-frame work.

Reach for a state machine when an entity's behaviour splits into clear modes with obvious ways
in and out of each. For layered decisions with priorities and fallbacks, a
[behaviour tree](behaviour-trees.md) is usually a better fit.

One file can drive any number of entities. Each entity gets its own copy, with its own current
state, its own blackboard and its own script variables.

## Creating a state machine

1. In the Content Explorer, choose **Create New > State Machine** and name the file.
2. Double-click it to open the state machine editor.
3. Select an entity, add a **State Machine** component in the Properties panel, and pick the
   file from its dropdown.

The state machine starts in its initial state when you press play.

## The editor

![The state machine editor](assets/StateMachineView.png)

The canvas shows each state as a node, plus an **Entry** node whose arrow points at the
**initial state** - the state the machine starts in - and an **Any State** node, whose arrows
apply from every state.

- **Add a state:** right-click the canvas and choose **Add State**, or drag from the bar along
  the bottom of a state into empty space to add a state with a transition to it already drawn.
- **Draw a transition:** drag from the bar along the bottom of one state (or Any State) and drop
  it anywhere on another. Two states that change to each other get a pair of side by side
  arrows.
- **Set the initial state:** select the Entry node and pick a state from the **Initial state**
  dropdown, or drag from the bar under the Entry node onto a state.
- **Delete:** select and press `Del`, or right-click a state or arrow. The Entry and Any State
  nodes can't be deleted or duplicated.
- **Edit a state:** select it to set its name and script in the panel on the right. The panel
  also lists the transitions it checks, in order, with buttons to move each one up or down and to
  copy its `ChangeState` call.
- **Edit a transition:** select an arrow to add, remove and reorder its conditions. Hovering an
  arrow shows its conditions.
- **Several transitions one way:** all the transitions from one state to another share one
  arrow, which gets a double arrowhead, and the number of transitions when there are more than
  two. Select the arrow to pick which of them to edit, or to add or remove one; deleting the arrow
  deletes them all.
- **Edit the blackboard:** with nothing selected, the panel shows the blackboard's keys and their
  starting values.
- **Undo, copy and paste:** the usual shortcuts work, including `Ctrl+D` to duplicate.
- **View menu:** **Zoom to content** fits every state on screen, and **Auto layout** arranges
  the states in columns by how far they are from the Entry.

State names must be unique, as scripts change state by name, and `AnyState` is reserved for the
Any State node. Renaming a state doesn't update the `ChangeState` calls in your scripts.

## The blackboard

Each state machine has a blackboard of named values - Bool, Int, Float, Double, String, Vec2 and
Vec3 - the same kind a [behaviour tree](behaviour-trees.md) uses. The file holds the starting
values, and each entity gets its own copy when the game starts.

Gameplay scripts set values through the component, and state scripts through a `Blackboard`
global:

```lua
-- A gameplay script on the player
local stateMachine = CurrentEntity:GetStateMachineComponent()
stateMachine:GetBlackboard():SetFloat("Speed", speed)
```

A key that isn't in the blackboard reads as `false`, `0` or an empty string. Renaming a key in the
editor updates every condition that tests it. The editor warns about a condition whose key is
missing from the blackboard or has a different type.

### Triggers

A **trigger** is a Bool key with **Trigger** ticked. A gameplay script sets it with
`stateMachine:SetTrigger("Attack")`, which returns `false` if the key isn't a trigger. A trigger
is cleared when a transition that tests it fires, so one button press can't fire the same
transition twice. If nothing tests it by the end of the state machine's next update, it's cleared
anyway, so a press made in a state that doesn't use it isn't remembered for later.

## Transitions

Select an arrow to give it **conditions**. All of a transition's conditions must pass for it to
fire; for "either of these", add a second transition to the arrow, or drag another arrow between
the same states.

| Condition | Passes when |
|---|---|
| **Compare** | A blackboard value compares true against a value: `==` and `!=` for any type; `<`, `<=`, `>` and `>=` for Int, Float and Double |
| **Trigger** | A trigger key is set |
| **Time in state** | The current state has been active for at least this many seconds |

A transition **with conditions** is automatic: it fires on its own when they all pass, and its
arrow is drawn in the full colour. A transition **with no conditions** is manual: it never fires
on its own, is taken only when a script calls `ChangeState`, and its arrow is drawn dimmed (an
arrow is dimmed only when all its transitions are manual). An arrow that should fire straight
away uses **Time in state** at least 0.

When several automatic arrows leave the same state, they're checked in order and the first that
passes wins. Change the order with the up and down buttons in the state's panel.

### Any State

The Any State node's arrows apply from every state, so "go to Hurt when hit" or "go to Dead when
health reaches zero" is one arrow rather than one from every state. Its arrows:

- are checked before the current state's own arrows
- never change to the state that's already active
- can be manual, so a script can `ChangeState("Dead")` from anywhere

## State scripts

A state's script can define any of these functions - all are optional:

| Function | Called |
|---|---|
| `OnStateEntry()` | Once, when the state becomes active. |
| `OnStateUpdate(deltaTime)` | Every frame while the state is active. |
| `OnStateExit()` | Once, when the machine leaves the state. |

The script runs with these globals:

- `CurrentEntity` - the entity the state machine is on
- `CurrentScene` - the currently loaded [Scene](LuaAPI/Scene.md)
- `StateMachine` - this entity's state machine, with `StateMachine.ChangeState(name)`,
  `StateMachine.GetCurrentStateName()` and `StateMachine.GetPreviousStateName()`
- `Blackboard` - this entity's copy of the state machine's [blackboard](#the-blackboard)

Each state gets its own copy of its script, so `local` variables at the top of the file belong
to that state on that entity. Several states can share one script file - each still gets its own
copy, and `StateMachine.GetCurrentStateName()` in `OnStateEntry` tells it which state it is.

With the transitions on the arrows, a state script mostly plays animations and does the state's
per-frame work:

```lua
-- Walk.lua: Walk's arrows to Idle and Attack test Speed and the Attack trigger
function OnStateEntry()
    CurrentEntity:GetAnimatedSpriteComponent().Animation = "Walk"
end

function OnStateUpdate(deltaTime)
    Blackboard:SetFloat("Stamina", Blackboard:GetFloat("Stamina") - deltaTime)
end
```

### How changes happen

Each frame the state machine:

1. Enters the initial state, on the first update.
2. Adds the frame's time to the time in state.
3. Runs the current state's `OnStateUpdate`.
4. If that called `ChangeState`, makes that change.
5. Otherwise checks the Any State arrows, then the current state's arrows, in order. The first
   that passes clears the triggers it tested, and the state changes: the old state's
   `OnStateExit` runs, followed by the new state's `OnStateEntry`, and the time in state starts
   again from zero.
6. Clears any triggers still set.

So every state gets at least one `OnStateUpdate` before an arrow can take it out, a script's own
`ChangeState` takes precedence over the arrows in the same frame, and at most one arrow fires per
frame.

### ChangeState

`ChangeState` is for the cases the conditions don't cover. It only follows a drawn arrow - manual
or automatic - from the current state or from Any State. Anywhere else it logs an error naming the
two states, returns `false` and leaves the state alone; to fix it, draw the missing arrow (or an
Any State arrow).

When a state's own script calls `ChangeState`, the change waits until the function it was
called from returns. Then the old state's `OnStateExit` runs, followed by the new state's
`OnStateEntry`. The new state's `OnStateUpdate` first runs on the next frame. If `ChangeState`
is called more than once in the same function, the last call wins.

A state can change again straight from `OnStateEntry`, along its own arrows, which is handy for
states that only decide where to go next. To stop a mistake from freezing the game, a chain of more than 16
changes in a row is cut off with an error. `ChangeState` calls made from `OnStateExit` are
ignored.

Changing to the state that's already active does nothing, and changing to a state that doesn't
exist logs an error and leaves the current state alone.

## Controlling a state machine from other scripts

A gameplay script drives an entity's state machine through its
[State Machine component](Components/scripting-ai/StateMachineComponent.md): it sets blackboard
values and triggers, and the arrows do the rest.

```lua
function OnUpdate(deltaTime)
    local stateMachine = CurrentEntity:GetStateMachineComponent()
    stateMachine:GetBlackboard():SetInt("Health", health)
    if Input.IsKeyPressed(' ') then
        stateMachine:SetTrigger("Attack")
    end
end
```

`ChangeState` also works from a gameplay script, along a drawn arrow, and takes effect
immediately.

## File format

`.statemachine` files are XML, so they can also be written by hand:

```xml
<StateMachine FormatVersion="2" InitialState="Idle">
    <Blackboard>
        <Bool Key="Attack" Value="false" Trigger="true"/>
        <Int Key="Health" Value="100"/>
        <Float Key="Speed" Value="0"/>
    </Blackboard>
    <Entry x="0" y="0"/>
    <AnyState x="0" y="200"/>
    <State Name="Idle" Filepath="Scripts/Player/Idle.lua" x="200" y="0"/>
    <State Name="Walk" Filepath="Scripts/Player/Walk.lua" x="440" y="0"/>
    <State Name="Attack" Filepath="Scripts/Player/Attack.lua" x="440" y="160"/>
    <State Name="Dead" Filepath="Scripts/Player/Dead.lua" x="200" y="300"/>
    <Transition From="Idle" To="Attack">
        <Trigger Key="Attack"/>
    </Transition>
    <Transition From="Idle" To="Walk">
        <Compare Key="Speed" Type="Float" Op="Greater" Value="0.1"/>
    </Transition>
    <Transition From="Walk" To="Idle">
        <Compare Key="Speed" Type="Float" Op="LessOrEqual" Value="0.1"/>
    </Transition>
    <Transition From="Attack" To="Idle">
        <TimeInState Min="0.75"/>
    </Transition>
    <Transition From="AnyState" To="Dead">
        <Compare Key="Health" Type="Int" Op="LessOrEqual" Value="0"/>
    </Transition>
</StateMachine>
```

- `<Blackboard>` lists the starting values, one element per key named after its type: `Bool`,
  `Int`, `Float`, `Double` and `String` with a `Value`, `Vec2` and `Vec3` with `X`, `Y` and `Z`.
  `Trigger="true"` marks a Bool as a trigger.
- A `<Transition>` with no child elements is manual. Its conditions are `<Compare>` (`Key`, `Type`,
  `Op` and `Value`, or a `<Vector X Y Z>` child for Vec2 and Vec3), `<Trigger Key>` and
  `<TimeInState Min>`. `Op` is `Equal`, `NotEqual`, `Less`, `LessOrEqual`, `Greater` or
  `GreaterOrEqual`.
- A state's transitions are checked in the order they appear. `From="AnyState"` is a transition
  from the Any State node.
- `x` and `y` are only used by the editor; if every state leaves them out, the editor lays the
  states out automatically.

A file that breaks these rules - a state named `AnyState`, a transition to a state that doesn't
exist, an unknown condition - is reported in the Console with the line, and the part that's wrong
is left out.

Files from Attercop 0.0.3 and earlier (format 1) are upgraded when they're loaded, and written in
the new format when the project is first opened in a newer Editor: they get an empty blackboard
and an Any State node, and keep every arrow as a manual transition. As the arrows
now limit `ChangeState`, a script that changed state where no arrow is drawn reports an error
naming the two states; draw the missing arrow to fix it.
