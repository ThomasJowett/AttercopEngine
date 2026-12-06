#pragma once

#include "Asset/SpriteSheet.h"
#include "Core/Colour.h"

#include "Core/Application.h"
#include "Utilities/FileUtils.h"
#include "Utilities/SerializationUtils.h"
#include "Reflection/ReflectionFwd.h"
#include "Animation/Animation.h"
#include "Core/core.h"

#include <cstdint>
#include <string>
#include <vector>

struct FiredAnimationEvent
{
	enum class Type { Event, Finished };
	Type type = Type::Event;
	std::string name; // empty for Finished
};

struct AnimatedSpriteComponent
{
	Colour tint{ 1.0f, 1.0f,1.0f,1.0f };
	Ref<SpriteSheet> spriteSheet;
	std::string animation;
	uint32_t currentFrame = 0;

	AnimatedSpriteComponent() = default;
	AnimatedSpriteComponent(const AnimatedSpriteComponent& other) = default;
	AnimatedSpriteComponent& operator=(const AnimatedSpriteComponent&) = default;

	// Returns the events crossed this call in frame order, plus Finished each time the last frame ends
	std::vector<FiredAnimationEvent> Animate(float deltaTime);
	static void Describe(Reflection::Builder<AnimatedSpriteComponent>& c);

private:
	float m_CurrentFrameTime = 0.0f;
	// Clip Animate last played, so a change of clip restarts it at frame 0
	std::string m_PlayingAnimation;

	void EnterFrame(const Animation& animationRef, std::vector<FiredAnimationEvent>& fired) const;
};
