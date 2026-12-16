#include "AudioSourceComponent.h"

#include "Reflection/Describe.h"
#include "Scripting/Lua/LuaBindings.h"
#include "Asset/AudioClip.h"

namespace AudioSourceComponentReflection
{
	REFLECT_LUA_BEGIN(AudioSourceComponent)
		REFLECT_LUA_FUNCTION(Play, "Start or resume playback")
		REFLECT_LUA_FUNCTION(Pause, "Pause playback")
		REFLECT_LUA_FUNCTION(Stop, "Stop playback and rewind to the start")
	REFLECT_LUA_END()
}

void AudioSourceComponent::Describe(Reflection::Builder<AudioSourceComponent>& c)
{
	c.LuaFunctions(&AudioSourceComponentReflection::RegisterLuaFunctions);
	c.Name("AudioSource").Category("Audio")
		.Description("Plays an audio clip from the entity's position");

	c.Field<&AudioSourceComponent::audioClip>("Clip", "The audio clip to play").MainAsset();
	c.Field<&AudioSourceComponent::volume>("Volume", "Volume multiplier, 1 being the clip's own volume")
		.Range(0.0f, 1.0f).Speed(0.01f);
	c.Field<&AudioSourceComponent::pitch>("Pitch", "Playback speed and pitch multiplier")
		.Range(0.0f, 3.0f).Speed(0.01f);
	c.Field<&AudioSourceComponent::loop>("Loop", "Restart the clip when it finishes");
	c.Field<&AudioSourceComponent::minDistance>("MinDistance", "Distance from the listener within which the clip plays at full volume, in world units")
		.Range(0.0f, 100.0f).Speed(0.5f);
	c.Field<&AudioSourceComponent::maxDistance>("MaxDistance", "Distance from the listener beyond which the clip stops getting quieter, in world units")
		.Range(0.0f, 100.0f).Speed(0.5f);
	c.Field<&AudioSourceComponent::rolloff>("Rolloff", "How quickly the volume falls off between MinDistance and MaxDistance")
		.Range(0.0f, 100.0f).Speed(0.5f);
	c.Field<&AudioSourceComponent::stream>("Stream", "Stream the clip from disk instead of decoding it all up front");
	c.Field<&AudioSourceComponent::playOnStart>("PlayOnStart", "Start playing when the scene starts");
}
