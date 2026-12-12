#include "SceneSerializer.h"

#include "Utils/SerializationUtils.h"
#include "Scene.h"
#include "Entity/EntityID.h"
#include "Entity/EntityIDComponent.h"
#include "Entity/NameComponent.h"
#include "Entity/DisabledComponent.h"
#include "PekanLogger.h"

#include <algorithm>
#include <cmath>

using json = nlohmann::ordered_json;

namespace Pekan
{

	/// A struct holding the values of the top-level JSON fields of an entity.
	struct EntityTopLevelData
	{
		EntityID id = INVALID_ENTITY_ID;
		std::string name = "";
		bool enabled = true;
		const json* componentsData = nullptr;
	};

	/// Checks for non-finite floating-point values throughout the JSON hierarchy,
	/// including values nested in arrays and objects.
	/// JSON dump() would silently write those values as null.
	static bool containsNonFiniteNumber(const json& data)
	{
		if (data.is_number_float())
		{
			return !std::isfinite(data.get<double>());
		}
		if (data.is_structured())
		{
			return std::any_of(data.begin(), data.end(), containsNonFiniteNumber);
		}
		return false;
	}

	/// Deserializes the format version of a given scene JSON object.
	/// Returns true on success, false on error.
	static bool deserializeFormatVersion(const json& sceneData, FormatVersion& formatVersion)
	{
		// Get the format version.
		const auto itFormatVersion = sceneData.find("formatVersion");
		if (itFormatVersion == sceneData.end())
		{
			PK_LOG_ERROR("Failed to deserialize a scene. Scene file is missing the \"formatVersion\" field.", "Pekan");
			return false;
		}
		if (!itFormatVersion->is_object())
		{
			PK_LOG_ERROR("Failed to deserialize a scene. Scene file's \"formatVersion\" field is not an object.", "Pekan");
			return false;
		}

		// Get the major and minor version numbers.
		const auto itMajor = itFormatVersion->find("major");
		if (itMajor == itFormatVersion->end())
		{
			PK_LOG_ERROR("Failed to deserialize a scene. Scene file's \"formatVersion\" field is missing the \"major\" field.", "Pekan");
			return false;
		}
		const auto itMinor = itFormatVersion->find("minor");
		if (itMinor == itFormatVersion->end())
		{
			PK_LOG_ERROR("Failed to deserialize a scene. Scene file's \"formatVersion\" field is missing the \"minor\" field.", "Pekan");
			return false;
		}
		if (!itMajor->is_number_integer())
		{
			PK_LOG_ERROR("Failed to deserialize a scene. Scene file's \"formatVersion\" field's \"major\" field is not an integer.", "Pekan");
			return false;
		}
		if (!itMinor->is_number_integer())
		{
			PK_LOG_ERROR("Failed to deserialize a scene. Scene file's \"formatVersion\" field's \"minor\" field is not an integer.", "Pekan");
			return false;
		}

		const int versionMajor = itMajor->get<int>();
		const int versionMinor = itMinor->get<int>();
		formatVersion = { versionMajor, versionMinor };
		return true;
	}

	/// Validates the format version of a given scene JSON object.
	/// Returns true on valid format version, false on invalid/error.
	static bool validateFormatVersion(const json& sceneData, FormatVersion supportedVersion)
	{
		// Deserialize format version.
		FormatVersion formatVersion;
		if (!deserializeFormatVersion(sceneData, formatVersion))
		{
			return false;
		}
		// If major version is higher than supported, refuse to load.
		if (formatVersion.versionMajor > supportedVersion.versionMajor)
		{
			PK_LOG_ERROR("Cannot load a scene file with format version "
				<< formatVersion.versionMajor << "." << formatVersion.versionMinor
				<< " because its major version is higher than that of the supported format version "
				<< supportedVersion.versionMajor << "." << supportedVersion.versionMinor << ".", "Pekan");
			return false;
		}
		// If major version is the same as supported, but minor version is higher, log a warning and continue loading.
		if (formatVersion.versionMajor == supportedVersion.versionMajor && formatVersion.versionMinor > supportedVersion.versionMinor)
		{
			PK_LOG_WARNING("Loading a scene file with format version "
				<< formatVersion.versionMajor << "." << formatVersion.versionMinor
				<< " whose minor version is higher than that of the supported format version "
				<< supportedVersion.versionMajor << "." << supportedVersion.versionMinor
				<< ". Unknown components/fields will be ignored.", "Pekan");
		}

		return true;
	}

	/// Deserializes the scene type of a given scene JSON object.
	/// Returns true on success, false on error.
	static bool deserializeSceneType(const json& sceneData, std::string& sceneType)
	{
		const auto itSceneType = sceneData.find("sceneType");
		if (itSceneType == sceneData.end())
		{
			PK_LOG_ERROR("Failed to deserialize a scene. Scene file is missing the \"sceneType\" field.", "Pekan");
			return false;
		}
		if (!itSceneType->is_string())
		{
			PK_LOG_ERROR("Failed to deserialize a scene. Scene file's \"sceneType\" field is not a string.", "Pekan");
			return false;
		}

		sceneType = itSceneType->get<std::string>();
		return true;
	}

	/// Validates the scene type of a given scene JSON object.
	/// Returns true on valid scene type, false on invalid/error.
	static bool validateSceneType(const json& sceneData, const std::string& supportedSceneType)
	{
		std::string sceneType;
		if (!deserializeSceneType(sceneData, sceneType))
		{
			return false;
		}
		if (sceneType != supportedSceneType)
		{
			PK_LOG_ERROR("Cannot load a scene of type \"" << sceneType
				<< "\". This serializer supports only scenes of type \"" << supportedSceneType << "\".", "Pekan");
			return false;
		}

		return true;
	}

	/// Deserializes the ID of a given entity JSON object.
	/// Returns true on success, false on error.
	static bool deserializeEntityId(const json& entityData, EntityID& id)
	{
		const auto itId = entityData.find("id");
		if (itId == entityData.end())
		{
			PK_LOG_ERROR("Failed to deserialize an entity from a scene file. Entity object is missing the \"id\" field.", "Pekan");
			return false;
		}
		if (!SerializationUtils::deserializeEntityID(*itId, id))
		{
			PK_LOG_ERROR("Failed to deserialize an entity from a scene file. Entity object's ID is invalid.", "Pekan");
			return false;
		}

		return true;
	}

	/// Deserializes the name of a given entity JSON object.
	/// `id` is the entity's already deserialized ID, used only to identify the entity in error messages.
	/// Returns:
	/// - true, on success (non-empty name retrieved successfully, or name missing/null)
	/// - false, on error (name exists but is invalid, e.g. a number or an empty string)
	static bool deserializeEntityName(const json& entityData, EntityID id, std::string& name)
	{
		// Get entity's name.
		const auto itName = entityData.find("name");
		if (itName == entityData.end() || itName->is_null())
		{
			// A missing or null name is valid and means that the entity is unnamed.
			name.clear();
			return true;
		}
		if (!itName->is_string())
		{
			PK_LOG_ERROR("Failed to deserialize entity with ID " << id
				<< " from a scene file. Entity's \"name\" field must be a string or null.", "Pekan");
			return false;
		}

		name = itName->get<std::string>();
		if (name.empty())
		{
			PK_LOG_ERROR("Failed to deserialize entity with ID " << id << " from a scene file. Entity's name cannot be empty.", "Pekan");
			return false;
		}
		return true;
	}

	/// Deserializes the enabled status of a given entity JSON object.
	/// `id` is the entity's already deserialized ID, used only to identify the entity in error messages.
	/// If the "enabled" property is missing in the entity JSON data, the enabled status is explicitly set to true.
	/// Returns true on success, false on error.
	static bool deserializeEntityEnabled(const json& entityData, EntityID id, bool& enabled)
	{
		// Get entity's enabled status
		const auto itEnabled = entityData.find("enabled");
		if (itEnabled == entityData.end())
		{
			// A missing enabled status is valid and it means the entity is enabled.
			enabled = true;
			return true;
		}
		if (!itEnabled->is_boolean())
		{
			PK_LOG_ERROR("Failed to deserialize entity with ID " << id << " from a scene file. Entity object's \"enabled\" field is not a boolean.", "Pekan");
			return false;
		}

		enabled = itEnabled->get<bool>();
		return true;
	}

	/// Retrieves the components data (a JSON object itself) of a given entity JSON object.
	/// `id` is the entity's already-deserialized ID, used only to identify the entity in error messages.
	/// Returns true on success, false on error.
	static bool getEntityComponentsData(const json& entityData, EntityID id, const json*& componentsData)
	{
		// Get entity's components object
		const auto itComponents = entityData.find("components");
		if (itComponents == entityData.end())
		{
			PK_LOG_ERROR("Failed to deserialize entity with ID " << id << " from a scene file. Entity object is missing the \"components\" field.", "Pekan");
			return false;
		}
		if (!itComponents->is_object())
		{
			PK_LOG_ERROR("Failed to deserialize entity with ID " << id << " from a scene file. Entity object's \"components\" field is not an object.", "Pekan");
			return false;
		}

		componentsData = &(*itComponents);
		return true;
	}

	/// Deserializes the ID, the name and the enabled status of a given entity JSON object.
	/// Returns true on success, false on error.
	static bool deserializeEntityIdNameEnabled
	(
		const json& entityData,
		EntityID& id,
		std::string& name,
		bool& enabled
	)
	{
		if (!entityData.is_object())
		{
			PK_LOG_ERROR("Failed to deserialize an entity from a scene file. The entity is not an object.", "Pekan");
			return false;
		}

		// Deserialize ID
		if (!deserializeEntityId(entityData, id))
		{
			return false;
		}
		// Deserialize name
		if (!deserializeEntityName(entityData, id, name))
		{
			return false;
		}
		// Deserialize enabled status
		if (!deserializeEntityEnabled(entityData, id, enabled))
		{
			return false;
		}

		return true;
	}

	/// Returns true if the given key is a known top-level field of a scene file.
	static bool isKnownSceneKey(const std::string& key)
	{
		return
			key == "formatVersion" ||
			key == "sceneType" ||
			key == "settings" ||
			key == "entities";
	}

	/// Logs a warning for each unknown top-level field in a given scene JSON object.
	/// Unknown keys are skipped, they do NOT abort the load.
	static void warnUnknownSceneKeys(const json& sceneData)
	{
		for (auto it = sceneData.begin(); it != sceneData.end(); ++it)
		{
			if (!isKnownSceneKey(it.key()))
			{
				PK_LOG_WARNING("Ignoring unknown field \"" << it.key()
					<< "\" because it is not a valid top-level field of a scene file.", "Pekan");
			}
		}
	}

//////////
//////////
//////////

	std::string SceneSerializer::serialize(const Scene& scene) const
	{
		if (!preSerialize(scene))
		{
			return {};
		}

		try
		{
			const entt::registry& registry = scene.getRegistry();

			// The root of the JSON object. Will contain all scene data, serialized.
			json sceneData = json::object();

			// Write format version metadata.
			sceneData["formatVersion"] =
			{
				{"major", FORMAT_VERSION_SUPPORTED.versionMajor},
				{"minor", FORMAT_VERSION_SUPPORTED.versionMinor}
			};

			// Write scene type metadata.
			sceneData["sceneType"] = getSceneType();

			// Write settings object, empty for now.
			sceneData["settings"] = json::object();

			// Write the entities array.
			json entitiesData;
			if (!serializeEntities(scene, registry, entitiesData))
			{
				return {};
			}
			sceneData["entities"] = std::move(entitiesData);

			// Return the scene data as a JSON string,
			// formatted with 4 spaces for readability.
			return sceneData.dump(4);
		}
		catch (const json::exception& e)
		{
			PK_LOG_ERROR("Failed to serialize a scene (JSON error: " << e.what() << ").", "Pekan");
		}

		return {};
	}

	bool SceneSerializer::deserialize(const std::string& jsonText, Scene& scene) const
	{
		if (!scene.getEntities().empty())
		{
			PK_LOG_ERROR("Failed to deserialize a scene. The destination scene must be empty.", "Pekan");
			return false;
		}

		try
		{
			// Parse the given JSON text into a JSON object containing all scene data.
			json sceneData = json::parse(jsonText);

			// Warn about unknown top-level fields and skip them.
			warnUnknownSceneKeys(sceneData);

			// Check if scene's format version is supported.
			if (!validateFormatVersion(sceneData, FORMAT_VERSION_SUPPORTED))
			{
				return false;
			}
			// Check if scene's type is supported by this serializer.
			if (!validateSceneType(sceneData, getSceneType()))
			{
				return false;
			}

			//////////
			// NOTE: We can deserialize settings here, but we don't support any settings yet,
			//       and the "settings" field is optional, so there's nothing to do yet.
			//////////


			std::unordered_map<EntityID, entt::entity> entityIdToEntityMap;
			// Deserialize all entities
			if (!deserializeEntities(sceneData, scene, entityIdToEntityMap))
			{
				return false;
			}

			// Perform post-deserialization operations.
			if (!postDeserialize(scene, entityIdToEntityMap))
			{
				return false;
			}

			return true;
		}
		catch (const json::parse_error& e)
		{
			PK_LOG_ERROR("Failed to deserialize a scene. Scene file contains invalid JSON syntax (JSON parse error: "
				<< e.what() << ").", "Pekan");
		}
		catch (const json::exception& e)
		{
			PK_LOG_ERROR("Failed to deserialize a scene. Scene file contains invalid data (JSON error: "
				<< e.what() << ").", "Pekan");
		}

		return false;
	}

	bool SceneSerializer::serializeEntities(const Scene& scene, const entt::registry& registry, json& entitiesData) const
	{
		entitiesData = json::array();

		// Iterate over all entities in the scene.
		for (const entt::entity entity : scene.getEntities())
		{
			PK_ASSERT_QUICK(registry.all_of<EntityIDComponent>(entity));
			const EntityID id = registry.get<EntityIDComponent>(entity).id;
			const NameComponent* nameComponent = registry.try_get<NameComponent>(entity);

			// The JSON object for this entity.
			json entityData = json::object();

			// Write entity ID.
			entityData["id"] = id;

			// Write entity name, if NameComponent is present and non-empty.
			// Otherwise it's okay to omit the field, as entity names are optional.
			if (nameComponent != nullptr && !nameComponent->name.empty())
			{
				entityData["name"] = nameComponent->name;
			}

			// Write enabled status, if DisabledComponent is present.
			// Otherwise it's okay to omit the field, as entities are enabled by default.
			const bool isEnabled = !registry.all_of<DisabledComponent>(entity);
			if (!isEnabled)
			{
				entityData["enabled"] = false;
			}

			// Create the components sub-object using the scene-type-specific serializer.
			json componentsData = serializeComponents(entity, registry);

			// Check each serialized component for non-finite numbers and abort the save if any are found.
			for (auto it = componentsData.cbegin(); it != componentsData.cend(); ++it)
			{
				if (containsNonFiniteNumber(it.value()))
				{
					PK_LOG_ERROR("Failed to serialize a scene. Component \"" << it.key() << "\" on entity with ID "
						<< id << " contains a non-finite number.", "Pekan");
					return false;
				}
			}

			// Write the components sub-object.
			entityData["components"] = std::move(componentsData);

			// Entity data object is now complete.
			// Add it to the entities array.
			entitiesData.push_back(std::move(entityData));
		}

		return true;
	}

	bool SceneSerializer::deserializeEntities
	(
		const json& sceneData,
		Scene& scene,
		std::unordered_map<EntityID, entt::entity>& entityIdToEntityMap
	) const
	{
		PK_ASSERT_QUICK(entityIdToEntityMap.empty());

		// Get the entities array.
		const auto itEntities = sceneData.find("entities");
		if (itEntities == sceneData.end())
		{
			PK_LOG_ERROR("Failed to deserialize a scene. Scene file is missing the \"entities\" field.", "Pekan");
			return false;
		}
		if (!itEntities->is_array())
		{
			PK_LOG_ERROR("Failed to deserialize a scene. Scene file's \"entities\" field is not an array.", "Pekan");
			return false;
		}

		entt::registry& registry = scene.getRegistry();

		// A set of all entity IDs loaded so far.
		std::unordered_set<EntityID> entityIdsSet;

		// A list of all entity IDs loaded so far.
		std::vector<EntityID> entityIds(itEntities->size());

		// A list of the entt handles of all entities created so far.
		std::vector<entt::entity> entities(itEntities->size());

		// A map from each entity's name to its ID.
		std::unordered_map<std::string, EntityID> entityNameToIdMap;

		// Deserialize each entity from the array into the scene,
		// handling the entity's ID, name and enabled status.
		// Components are handled later in another loop, because we first need to know
		// the names of all entities in the scene (we need entityNameToIdMap to be filled).
		for (size_t i = 0; i < itEntities->size(); ++i)
		{
			const auto& entityData = (*itEntities)[i];

			// Deserialize entity's ID, name and enabled status from entity data.
			EntityID entityId = INVALID_ENTITY_ID;
			std::string entityName = "";
			bool entityEnabled = true;
			if (!deserializeEntityIdNameEnabled(entityData, entityId, entityName, entityEnabled))
			{
				return false;
			}

			PK_ASSERT_QUICK(entityId != INVALID_ENTITY_ID);
			// Don't allow duplicate IDs.
			if (entityIdsSet.contains(entityId))
			{
				PK_LOG_ERROR("Failed to deserialize a scene. Scene file contains more than one entity with ID " << entityId << ".", "Pekan");
				return false;
			}
			entityIdsSet.insert(entityId);
			entityIds[i] = entityId;

			// Map entity name to entity ID in the entity name to ID map, if the entity has a name at all.
			if (!entityName.empty())
			{
				const auto [it, inserted] = entityNameToIdMap.emplace(entityName, entityId);
				// If the entity name was NOT inserted, it means it was already in the map. In other words
				// the name is ambiguous (2 or more entities share that name)
				// so we need to map it to INVALID_ENTITY_ID (that's how we indicate ambiguous names in this map)
				if (!inserted)
				{
					it->second = INVALID_ENTITY_ID;
				}
			}

			// Create an entity in the scene
			const entt::entity entity = scene.createEntity(entityId);
			// and insert its entt handle in the entities list and in the entity ID -> entt handle map
			entities[i] = entity;
			PK_ASSERT_QUICK(!entityIdToEntityMap.contains(entityId));
			entityIdToEntityMap.emplace(entityId, entity);
			// If entity's deserialized name is not empty, emplace a NameComponent on the entity
			if (!entityName.empty())
			{
				registry.emplace<NameComponent>(entity, entityName);
			}
			// If entity's deserialized enabled status is false, disable the entity
			if (!entityEnabled)
			{
				scene.disableEntity(entity);
			}
		}

		// Deserialize the components of each entity
		for (size_t i = 0; i < itEntities->size(); ++i)
		{
			const auto& entityData = (*itEntities)[i];
			const EntityID entityId = entityIds[i];
			const entt::entity entity = entities[i];

			// Get components data from entity data.
			const json* componentsData = nullptr;
			if (!getEntityComponentsData(entityData, entityId, componentsData))
			{
				return false;
			}

			// Deserialize entity's components from components data
			if (!deserializeComponents(*componentsData, entity, registry, entityNameToIdMap))
			{
				PK_LOG_ERROR("Failed to deserialize the components of entity with ID " << entityId << " from a scene file.", "Pekan");
				return false;
			}
		}

		// Sync scene's "next EntityID" counter to the loaded entities.
		// If the counter cannot be synced, the scene could still be loaded successfully,
		// and it would be fine until a new entity is created in the scene,
		// that's when it would fail. That would be a midleading failure point
		// and tricky to debug, so it's better to refuse to load such scenes right away.
		if (!scene.syncNextEntityIdToEntities())
		{
			PK_LOG_ERROR("Failed to deserialize a scene, because we couldn't sync scene's \"next EntityID\" counter, "
				"which would leave the scene unable to generate IDs for new entities.", "Pekan");
			return false;
		}

		return true;
	}

} // namespace Pekan
