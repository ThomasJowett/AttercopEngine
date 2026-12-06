#include "BehaviourTreeSerializer.h"

#include "BehaviourTree.h"
#include "BlackboardSerializer.h"
#include "Decorators.h"
#include "Tasks.h"

#include "TinyXml2/tinyxml2.h"
#include "Logging/Instrumentor.h"
#include "Utilities/SerializationUtils.h"
#include "Utilities/FileUtils.h"
#include "Scene/AssetManager.h"
#include "Core/Application.h"
#include "Logging/Logger.h"
#include "math/Vector2f.h"

#include <memory>

namespace BehaviourTree
{
void Serializer::SerializeNode(tinyxml2::XMLElement* pElement, const Ref<Node> node)
{
	if (!node)
		return;

	tinyxml2::XMLElement* pNode = nullptr;

	auto SerializeCompositeNode = [&](const char* name, Ref<Composite> composite)
		{
			pNode = pElement->InsertNewChildElement(name);
			for (const auto& child : *composite)
			{
				SerializeNode(pNode, child);
			}
		};

	auto SerializeDecorator = [&](const char* name, Ref<Decorator> decorator)
		{
			pNode = pElement->InsertNewChildElement(name);
			SerializeNode(pNode, decorator->getChild());
		};

	// Composites -----------------------------------------
	if (Ref<StatefulSelector> statefulSelector = std::dynamic_pointer_cast<StatefulSelector>(node)) {
		SerializeCompositeNode("StatefulSelector", statefulSelector);
	}
	else if (Ref<MemSequence> memSequence = std::dynamic_pointer_cast<MemSequence>(node)) {
		SerializeCompositeNode("MemSequence", memSequence);
	}
	else if (Ref<ParallelSequence> parallelSequence = std::dynamic_pointer_cast<ParallelSequence>(node)) {
		SerializeCompositeNode("ParallelSequence", parallelSequence);
		if (parallelSequence->usesSuccessFailPolicy()) {
			pNode->SetAttribute("SuccessOnAll", parallelSequence->successOnAll());
			pNode->SetAttribute("FailOnAll", parallelSequence->failOnAll());
		}
		else {
			pNode->SetAttribute("MinSuccess", parallelSequence->getMinSuccess());
			pNode->SetAttribute("MinFail", parallelSequence->getMinFail());
		}
	}
	else if (Ref<Sequence> sequence = std::dynamic_pointer_cast<Sequence>(node)) {
		SerializeCompositeNode("Sequence", sequence);
	}
	else if (Ref<Selector> selector = std::dynamic_pointer_cast<Selector>(node)) {
		SerializeCompositeNode("Selector", selector);
	}

	// Decorators -----------------------------------------
	else if (Ref<BlackboardBool> blackboardBool = std::dynamic_pointer_cast<BlackboardBool>(node)) {
		SerializeDecorator("BlackboardBoolDecorator", blackboardBool);
		pNode->SetAttribute("Key", blackboardBool->getKey().c_str());
		pNode->SetAttribute("IsSet", blackboardBool->getIsSet());
	}
	else if (Ref<BlackboardCompare> blackboardCompare = std::dynamic_pointer_cast<BlackboardCompare>(node)) {
		SerializeDecorator("BlackboardCompareDecorator", blackboardCompare);
		pNode->SetAttribute("Key1", blackboardCompare->getKey1().c_str());
		pNode->SetAttribute("Key2", blackboardCompare->getKey2().c_str());
		pNode->SetAttribute("IsEqual", blackboardCompare->getIsEqual());
	}
	else if (Ref<Succeeder> succeeder = std::dynamic_pointer_cast<Succeeder>(node)) {
		SerializeDecorator("SucceederDecorator", succeeder);
	}
	else if (Ref<Failer> failer = std::dynamic_pointer_cast<Failer>(node)) {
		SerializeDecorator("FailerDecorator", failer);
	}
	else if (Ref<Inverter> inverter = std::dynamic_pointer_cast<Inverter>(node)) {
		SerializeDecorator("InverterDecorator", inverter);
	}
	else if (Ref<Repeater> repeater = std::dynamic_pointer_cast<Repeater>(node)) {
		SerializeDecorator("RepeaterDecorator", repeater);
		pNode->SetAttribute("Limit", repeater->getLimit());
	}
	else if (Ref<UntilSuccess> untilSuccess = std::dynamic_pointer_cast<UntilSuccess>(node)) {
		SerializeDecorator("UntilSuccessDecorator", untilSuccess);
	}
	else if (Ref<UntilFailure> untilFailure = std::dynamic_pointer_cast<UntilFailure>(node)) {
		SerializeDecorator("UntilFailureDecorator", untilFailure);
	}

	// Tasks -----------------------------------------
	else if (Ref<Wait> wait = std::dynamic_pointer_cast<Wait>(node)) {
		pNode = pElement->InsertNewChildElement("Wait");
		pNode->SetAttribute("WaitTime", wait->getWaitTime());
	}
	else if (Ref<CustomTask> customTask = std::dynamic_pointer_cast<CustomTask>(node)) {
		pNode = pElement->InsertNewChildElement("CustomTask");
		SerializationUtils::Encode(pNode, customTask->getScriptPath());
	}
	else if (Ref<RandomWait> randomWait = std::dynamic_pointer_cast<RandomWait>(node)) {
		pNode = pElement->InsertNewChildElement("RandomWait");
		pNode->SetAttribute("MinTime", randomWait->getMinTime());
		pNode->SetAttribute("MaxTime", randomWait->getMaxTime());
	}
	else if (Ref<SetBlackboard> setBlackboard = std::dynamic_pointer_cast<SetBlackboard>(node)) {
		pNode = pElement->InsertNewChildElement("SetBlackboard");
		const SetBlackboard::Value& value = setBlackboard->getValue();
		pNode->SetAttribute("Key", setBlackboard->getKey().c_str());
		pNode->SetAttribute("Type", BlackboardSerializer::ValueTypeName(value.type));
		BlackboardSerializer::SerializeValue(pNode, value);
	}
	else if (Ref<EmitSignal> emitSignal = std::dynamic_pointer_cast<EmitSignal>(node)) {
		pNode = pElement->InsertNewChildElement("EmitSignal");
		pNode->SetAttribute("Signal", emitSignal->getSignalName().c_str());
	}

	if (pNode) {
		Vector2f editorPosition = node->GetEditorPosition();
		pNode->SetAttribute("x", editorPosition.x);
		pNode->SetAttribute("y", editorPosition.y);
	}
	else {
		ENGINE_ERROR("Unknown behaviour tree node, not serialized");
	}
}

Ref<Node> Serializer::DeserializeNode(tinyxml2::XMLElement* pElement, BehaviourTree* behaviourTree)
{
	Vector2f position;

	pElement->QueryFloatAttribute("x", &position.x);
	pElement->QueryFloatAttribute("y", &position.y);

	auto DeserializeCompositeNode = [&](tinyxml2::XMLElement* pElement, Ref<Composite> composite)
		{
			composite->SetEditorPosition(position);
			tinyxml2::XMLElement* pChildElement = pElement->FirstChildElement();
			while (pChildElement) {
				if (Ref<Node> child = DeserializeNode(pChildElement, behaviourTree))
					composite->addChild(child);
				pChildElement = pChildElement->NextSiblingElement();
			}
		};

	auto DeserializeDecorator = [&](tinyxml2::XMLElement* pElement, Ref<Decorator> decorator)
		{
			decorator->SetEditorPosition(position);
			tinyxml2::XMLElement* child = pElement->FirstChildElement();
			if (child) {
				decorator->setChild(DeserializeNode(child, behaviourTree));
				if (child->NextSiblingElement())
					ENGINE_ERROR("Decorator can only have one child!");
			}
			else
				ENGINE_WARN("Decorator has no child node");
		};

	std::string name = pElement->Name();

	// Composites -----------------------------------------
	if (name == "Sequence")
	{
		Ref<Sequence> sequence = CreateRef<Sequence>();
		DeserializeCompositeNode(pElement, sequence);
		return sequence;
	}
	else if (name == "Selector")
	{
		Ref<Selector> selector = CreateRef<Selector>();
		DeserializeCompositeNode(pElement, selector);
		return selector;
	}
	else if (name == "StatefulSelector")
	{
		Ref<StatefulSelector> selector = CreateRef<StatefulSelector>();
		DeserializeCompositeNode(pElement, selector);
		return selector;
	}
	else if (name == "MemSequence")
	{
		Ref<MemSequence> sequence = CreateRef<MemSequence>();
		DeserializeCompositeNode(pElement, sequence);
		return sequence;
	}
	else if (name == "ParallelSequence")
	{
		Ref<ParallelSequence> sequence;
		if (pElement->Attribute("MinSuccess") || pElement->Attribute("MinFail"))
			sequence = CreateRef<ParallelSequence>(pElement->IntAttribute("MinSuccess", 1), pElement->IntAttribute("MinFail", 1));
		else
			sequence = CreateRef<ParallelSequence>(pElement->BoolAttribute("SuccessOnAll", true), pElement->BoolAttribute("FailOnAll", true));
		DeserializeCompositeNode(pElement, sequence);
		return sequence;
	}
	// Decorators -----------------------------------------
	else if (name == "BlackboardBoolDecorator")
	{
		const char* key = pElement->Attribute("Key");
		bool isSet = pElement->BoolAttribute("IsSet", true);

		Ref<BlackboardBool> decorator = CreateRef<BlackboardBool>(behaviourTree->getBlackboard(), key ? key : "key", isSet);
		DeserializeDecorator(pElement, decorator);
		return decorator;
	}
	else if (name == "BlackboardCompareDecorator")
	{
		const char* key1 = pElement->Attribute("Key1");
		const char* key2 = pElement->Attribute("Key2");
		bool isEqual = pElement->BoolAttribute("IsEqual", true);
		Ref<BlackboardCompare> decorator = CreateRef<BlackboardCompare>(behaviourTree->getBlackboard(), key1 ? key1 : "key1", key2 ? key2 : "key2", isEqual);
		DeserializeDecorator(pElement, decorator);
		return decorator;
	}
	else if (name == "SucceederDecorator")
	{
		Ref<Succeeder> decorator = CreateRef<Succeeder>();
		DeserializeDecorator(pElement, decorator);
		return decorator;
	}
	else if (name == "FailerDecorator")
	{
		Ref<Failer> decorator = CreateRef<Failer>();
		DeserializeDecorator(pElement, decorator);
		return decorator;
	}
	else if (name == "InverterDecorator")
	{
		Ref<Inverter> decorator = CreateRef<Inverter>();
		DeserializeDecorator(pElement, decorator);
		return decorator;
	}
	else if (name == "RepeaterDecorator")
	{
		Ref<Repeater> decorator = CreateRef<Repeater>(pElement->IntAttribute("Limit", 0));
		DeserializeDecorator(pElement, decorator);
		return decorator;
	}
	else if (name == "UntilSuccessDecorator")
	{
		Ref<UntilSuccess> decorator = CreateRef<UntilSuccess>();
		DeserializeDecorator(pElement, decorator);
		return decorator;
	}
	else if (name == "UntilFailureDecorator")
	{
		Ref<UntilFailure> decorator = CreateRef<UntilFailure>();
		DeserializeDecorator(pElement, decorator);
		return decorator;
	}
	// Tasks -----------------------------------------
	else if (name == "Wait")
	{
		float waitTime = pElement->FloatAttribute("WaitTime", 1.0f);
		Ref<Wait> wait = CreateRef<Wait>(behaviourTree, waitTime);
		wait->SetEditorPosition(position);
		return wait;
	}
	else if (name == "CustomTask")
	{
		std::filesystem::path filepath;
		SerializationUtils::Decode(pElement, filepath);
		Ref<CustomTask> customTask = CreateRef<CustomTask>(behaviourTree, filepath);
		customTask->SetEditorPosition(position);
		return customTask;
	}
	else if (name == "RandomWait")
	{
		Ref<RandomWait> randomWait = CreateRef<RandomWait>(behaviourTree, pElement->FloatAttribute("MinTime", 0.5f), pElement->FloatAttribute("MaxTime", 1.5f));
		randomWait->SetEditorPosition(position);
		return randomWait;
	}
	else if (name == "SetBlackboard")
	{
		SetBlackboard::Value value;
		BlackboardSerializer::ValueTypeFromName(pElement->Attribute("Type"), value.type);
		BlackboardSerializer::DeserializeValue(pElement, value);

		const char* key = pElement->Attribute("Key");
		Ref<SetBlackboard> setBlackboard = CreateRef<SetBlackboard>(behaviourTree, behaviourTree->getBlackboard(), key ? key : "", value);
		setBlackboard->SetEditorPosition(position);
		return setBlackboard;
	}
	else if (name == "EmitSignal")
	{
		const char* signalName = pElement->Attribute("Signal");
		Ref<EmitSignal> emitSignal = CreateRef<EmitSignal>(behaviourTree, signalName ? signalName : "");
		emitSignal->SetEditorPosition(position);
		return emitSignal;
	}

	else
	{
		ENGINE_ERROR("Unknown behaviour tree node {0}", name);
	}

	return nullptr;
}

bool Serializer::Serialize(const std::filesystem::path& filepath, BehaviourTree* behaviourTree)
{
	PROFILE_FUNCTION();

	tinyxml2::XMLDocument doc;
	tinyxml2::XMLElement* pRoot = doc.NewElement("BehaviourTree");


	doc.InsertFirstChild(pRoot);

	tinyxml2::XMLElement* pBlackboard = pRoot->InsertNewChildElement("Blackboard");

	BlackboardSerializer::Serialize(pBlackboard, *behaviourTree->getBlackboard());

	tinyxml2::XMLElement* pEntry = pRoot->InsertNewChildElement("Root");
	pEntry->SetAttribute("x", behaviourTree->GetEditorPosition().x);
	pEntry->SetAttribute("y", behaviourTree->GetEditorPosition().y);

	const Ref<Node> rootNode = behaviourTree->getRoot();

	if (rootNode) {
		SerializeNode(pEntry, rootNode);
	}

	if (!behaviourTree->getUnattached().empty()) {
		tinyxml2::XMLElement* pUnattached = pRoot->InsertNewChildElement("Unattached");
		for (const Ref<Node>& node : behaviourTree->getUnattached())
			SerializeNode(pUnattached, node);
	}

	tinyxml2::XMLError error = doc.SaveFile(filepath.string().c_str());

	return error == tinyxml2::XML_SUCCESS;
}

Ref<BehaviourTree> Serializer::Load(const std::filesystem::path& filepath)
{
	PROFILE_FUNCTION();

	std::filesystem::path relativePath = filepath.is_absolute() ? FileUtils::RelativePath(filepath, Application::GetOpenDocumentDirectory()) : filepath;

	if (AssetManager::HasBundle())
	{
		std::vector<uint8_t> data;
		if (AssetManager::GetFileData(relativePath, data))
			return Deserialize(relativePath, data);
	}

	return Deserialize(std::filesystem::absolute(Application::GetOpenDocumentDirectory() / relativePath));
}

Ref<BehaviourTree> Serializer::Deserialize(const std::filesystem::path& filepath)
{
	PROFILE_FUNCTION();

	tinyxml2::XMLDocument doc;

	if (doc.LoadFile(filepath.string().c_str()) == tinyxml2::XML_SUCCESS)
	{
		return LoadXML(&doc);
	}

	ENGINE_ERROR("could not load behaviour tree {0}. {1} on line {2}", filepath, doc.ErrorName(), doc.ErrorLineNum());
	return nullptr;
}

Ref<BehaviourTree> Serializer::Deserialize(const std::filesystem::path& filepath, const std::vector<uint8_t>& data)
{
	PROFILE_FUNCTION();
	tinyxml2::XMLDocument doc;
	if (doc.Parse((const char*)data.data(), data.size()) == tinyxml2::XML_SUCCESS)
	{
		return LoadXML(&doc);
	}
	ENGINE_ERROR("could not load behaviour tree {0}. {1} on line {2}", filepath, doc.ErrorName(), doc.ErrorLineNum());

	return nullptr;
}

Ref<BehaviourTree> Serializer::LoadXML(tinyxml2::XMLDocument* doc)
{
	PROFILE_FUNCTION();

	Ref<BehaviourTree> behaviourTree = CreateRef<BehaviourTree>();
	tinyxml2::XMLElement* pRoot = doc->FirstChildElement("BehaviourTree");
	if (!pRoot) {
		ENGINE_ERROR("Not a behaviour tree file");
		return nullptr;
	}

	// Blackboard
	tinyxml2::XMLElement* pBlackboardElement = pRoot->FirstChildElement("Blackboard");

	BlackboardSerializer::Deserialize(pBlackboardElement, *behaviourTree->getBlackboard());

	// Root Node
	tinyxml2::XMLElement* pRootElement = pRoot->FirstChildElement("Root");

	if (pRootElement) {
		Vector2f rootPosition;
		pRootElement->QueryFloatAttribute("x", &rootPosition.x);
		pRootElement->QueryFloatAttribute("y", &rootPosition.y);
		behaviourTree->SetEditorPosition(rootPosition);

		tinyxml2::XMLElement* pEntryElement = pRootElement->FirstChildElement();
		if (pEntryElement) {
			// Nodes are recursively deserialized
			Ref<Node> firstNode = DeserializeNode(pEntryElement, behaviourTree.get());
			if (firstNode)
				behaviourTree->setRoot(firstNode);
		}
	}
	else {
		ENGINE_ERROR("Behaviour tree must have a root node!");
		return nullptr;
	}

	if (tinyxml2::XMLElement* pUnattached = pRoot->FirstChildElement("Unattached")) {
		for (tinyxml2::XMLElement* pNode = pUnattached->FirstChildElement(); pNode; pNode = pNode->NextSiblingElement()) {
			if (Ref<Node> node = DeserializeNode(pNode, behaviourTree.get()))
				behaviourTree->addUnattached(node);
		}
	}
	return behaviourTree;
}
}


