#include "vendor/doctest.h"

#include "AI/BehaviourTree.h"
#include "AI/StateMachine.h"
#include "Asset/LuaScript.h"
#include "Asset/SpriteSheet.h"
#include "Animation/Animation.h"
#include "Core/core.h"
#include "Scene/Components.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Scene/SceneGraph.h"
#include "Physics/PhysicsEngine2D.h"
#include "Scene/Systems/AudioSystem.h"
#include "Scene/Systems/PhysicsSystem.h"
#include "Scripting/Lua/LuaManager.h"
#include "math/Vector3f.h"

#include "miniaudio/miniaudio.h"
#include "sol/sol.hpp"

#include <chrono>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

namespace SceneSystemTests
{
	std::vector<std::string> s_Calls;

	Ref<LuaScript> Script(const std::string& name, const std::string& source)
	{
		return CreateRef<LuaScript>(name + ".lua", std::vector<uint8_t>(source.begin(), source.end()));
	}

	Entity Scripted(Scene& scene, const std::string& name, const std::string& source)
	{
		Entity entity = scene.CreateEntity(name);
		entity.AddComponent<TransformComponent>();
		entity.AddComponent<LuaScriptComponent>().script = Script(name, source);
		return entity;
	}

	class RecordingLeaf : public BehaviourTree::Leaf
	{
	public:
		RecordingLeaf() : Leaf(nullptr) {}
		Status update(float deltaTime) override
		{
			s_Calls.push_back("behaviour trees");
			return Status::Running;
		}
	};

	// Moves the listener, so audio sees where it ends up only if it runs after state machines
	class RecordingState : public State
	{
	public:
		RecordingState(Entity listener) : State("Recording"), m_Listener(listener) {}
		void During(float deltaTime) override
		{
			s_Calls.push_back("state machines");
			m_Listener.GetComponent<TransformComponent>().SetPosition(Vector3f(5.0f, 0.0f, 0.0f));
		}

	private:
		Entity m_Listener;
	};
}

using namespace SceneSystemTests;

TEST_CASE("Each frame the systems run in order: animation, scripts, behaviour trees, state machines, then audio")
{
	LuaManager::Init();
	LuaManager::GetState().set_function("RecordCall", [](const std::string& call) { s_Calls.push_back(call); });
	s_Calls.clear();
	Scene scene("");

	// Its clip fires an event when it starts
	Ref<SpriteSheet> sheet = CreateRef<SpriteSheet>();
	sheet->AddAnimation("Run", 0, 2, 0.1f).AddEvent(0, "Start");
	Entity animated = Scripted(scene, "Animated", "function OnAnimationEvent(name, animation) RecordCall('animation') end");
	AnimatedSpriteComponent& sprite = animated.AddComponent<AnimatedSpriteComponent>();
	sprite.spriteSheet = sheet;
	sprite.animation = "Run";

	Scripted(scene, "Scripted", "function OnUpdate(deltaTime) RecordCall('scripts') end");

	Entity tree = scene.CreateEntity("Tree");
	tree.AddComponent<BehaviourTreeComponent>().behaviourTree = CreateRef<BehaviourTree::BehaviourTree>(CreateRef<RecordingLeaf>());

	Entity listener = scene.CreateEntity("Listener");
	listener.AddComponent<TransformComponent>();
	listener.AddComponent<AudioListenerComponent>().primary = true;

	Entity machine = scene.CreateEntity("Machine");
	Ref<StateMachine> stateMachine = CreateRef<StateMachine>();
	stateMachine->AddState(CreateRef<RecordingState>(listener));
	stateMachine->SetInitialState("Recording");
	machine.AddComponent<StateMachineComponent>().stateMachine = stateMachine;

	// No snapshot, so stopping doesn't reload the in-memory scripts from disk
	scene.OnRuntimeStart(false);
	ma_engine* audio = scene.GetSystem<AudioSystem>().GetEngine();
	REQUIRE(audio != nullptr);
	ma_engine_listener_set_position(audio, 0, 0.0f, 0.0f, 0.0f);

	scene.OnUpdate(0.01f);
	CHECK(s_Calls == std::vector<std::string>{ "animation", "scripts", "behaviour trees", "state machines" });
	CHECK(ma_engine_listener_get_position(audio, 0).x == 5.0f);

	scene.OnRuntimeStop();
}

TEST_CASE("A scene destroyed while running releases its audio engine")
{
	LuaManager::Init();
	Scope<Scene> scene = CreateScope<Scene>("");
	scene->OnRuntimeStart(false);
	REQUIRE(scene->GetSystem<AudioSystem>().GetEngine() != nullptr);

	scene.reset();
	// Gives the audio thread time to read the engine, which ASan reports if it was freed without being stopped
	std::this_thread::sleep_for(std::chrono::milliseconds(100));
	LuaManager::Shutdown();
}

TEST_CASE("Each fixed step the systems run in order: physics, world transforms, then scripts, whose moves are pushed next step")
{
	LuaManager::Init();
	Scene scene("");

	Entity body = scene.CreateEntity("Body");
	body.AddComponent<TransformComponent>().SetPosition(Vector3f(0.0f, 10.0f, 0.0f));
	body.AddComponent<RigidBody2DComponent>().type = RigidBody2DComponent::BodyType::DYNAMIC;
	body.AddComponent<BoxCollider2DComponent>();

	Entity child = scene.CreateEntity("Child");
	child.AddComponent<TransformComponent>().SetPosition(Vector3f(1.0f, 0.0f, 0.0f));
	SceneGraph::Reparent(child, body);

	Scripted(scene, "Scripted", "function OnFixedUpdate() RecordFixedStep() end");

	bool scriptsRan = false;
	float bodyY = 0.0f;
	Vector3f childWorld;
	LuaManager::GetState().set_function("RecordFixedStep", [&]()
		{
			scriptsRan = true;
			TransformComponent& transform = body.GetComponent<TransformComponent>();
			bodyY = transform.GetPosition().y;
			childWorld = child.GetComponent<TransformComponent>().GetWorldPosition();
			// Without the transform's change hooks, so only the push moves the body
			if (bodyY < 15.0f)
				transform.SetPosition(Vector3f(3.0f, 20.0f, 0.0f));
		});

	scene.OnRuntimeStart(false);
	scene.OnFixedUpdate();

	REQUIRE(scriptsRan);
	// Physics stepped before the scripts, and world transforms followed it
	CHECK(bodyY < 10.0f);
	CHECK(childWorld.x == doctest::Approx(1.0f));
	CHECK(childWorld.y == doctest::Approx(bodyY));
	// The script's move waits for the next step
	Vector2f bodyPosition;
	float bodyAngle = 0.0f;
	PhysicsEngine2D* physics = scene.GetSystem<PhysicsSystem>().GetEngine();
	REQUIRE(physics->GetBodyTransform(body.GetComponent<RigidBody2DComponent>().runtimeBody, bodyPosition, bodyAngle));
	CHECK(bodyPosition.x == 0.0f);

	// Which pushes it before stepping
	scene.OnFixedUpdate();
	REQUIRE(physics->GetBodyTransform(body.GetComponent<RigidBody2DComponent>().runtimeBody, bodyPosition, bodyAngle));
	CHECK(bodyPosition.x == 3.0f);
	CHECK(bodyPosition.y < 20.0f);
	CHECK(bodyY == bodyPosition.y);

	scene.OnRuntimeStop();
}

TEST_CASE("IsRunning is set by runtime start and cleared by stop, with or without physics in the scene")
{
	LuaManager::Init();
	Scene scene("");
	scene.CreateEntity("Plain").AddComponent<TransformComponent>();
	CHECK_FALSE(scene.IsRunning());

	scene.OnRuntimeStart();
	CHECK(scene.IsRunning());
	scene.OnRuntimeStop();
	CHECK_FALSE(scene.IsRunning());

	scene.OnRuntimeStart();
	CHECK(scene.IsRunning());
	scene.OnRuntimeStop();
	CHECK_FALSE(scene.IsRunning());
}
