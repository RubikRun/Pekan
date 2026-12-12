#pragma once

#include "Entity/EntityID.h"

#include <entt/entt.hpp>
#include <json.hpp>

#include <string>
#include <unordered_map>

namespace Pekan
{

	class Scene;

	// A struct representing the format version of a scene file.
	// It is used to determine the compatibility of a scene file with the current engine version.
	//
	// NOTE: Members are deliberately not named "major" and "minor"
	//       because some system headers define macros with those names
	//       (e.g. glibc's <sys/sysmacros.h> on Linux).
	struct FormatVersion
	{
		int versionMajor = 0;
		int versionMinor = 0;
	};

	// Base class for (de)serializing a Scene to/from a .pksc file.
	//
	// Handles everything that is common to all scene types:
	//   - reading/writing the top-level JSON structure
	//     (formatVersion, sceneType, settings, entities)
	//   - creating entities and emplacing EntityIDComponent, NameComponent, DisabledComponent
	//   - delegating component (de)serialization to virtual hooks.
	//
	// Subclasses are responsible for handling the components specific to their scene type
	// (e.g. Scene2DSerializer in Renderer2D handles all components valid for sceneType = "scene2d").
	class SceneSerializer
	{
	public: /* functions */

		virtual ~SceneSerializer() = default;

		// Serializes the given Scene to a JSON string in the .pksc format.
		// On failure, logs an error and returns an empty string.
		std::string serialize(const Scene& scene) const;

		// Deserializes a Scene from a .pksc JSON string (content of a .pksc file),
		// populating the given Scene with its contents. The destination Scene must be empty.
		//
		// Returns true on success, false on any fatal error. Fatal errors include:
		//   - malformed JSON
		//   - missing/unknown sceneType
		//   - file's formatVersion.major higher than the supported major version
		//   - duplicate EntityIDs
		//   - invalid entity name values (wrong type / empty string)
		//   - invalid parent name references (empty / not found / ambiguous due to duplicates)
		// Non-fatal issues (unknown component keys, unknown fields, higher minor version, ...)
		// are reported as warnings and the load continues.
		//
		// On failure the state of `scene` is unspecified.
		// Callers wanting transactional behavior should deserialize into a staging Scene
		// and only adopt it on success.
		bool deserialize(const std::string& jsonText, Scene& scene) const;

	private: /* functions */

		// Returns the value that's supposed to be in the JSON's "sceneType" field.
		// For example, Scene2DSerializer returns "scene2d".
		virtual std::string getSceneType() const = 0;

		// Optional hook to validate the scene before serialization. Logs an error and returns false on failure.
		virtual bool preSerialize(const Scene&) const { return true; }

		// Serializes all components on the given entity that are relevant to this scene type.
		//
		// The returned JSON value must be an object whose keys are component type names
		// (e.g. "Transform2D", "RectangleGeometry", ...) and whose values are component data.
		virtual nlohmann::ordered_json serializeComponents(entt::entity entity, const entt::registry& registry) const = 0;

		// Deserializes a given components JSON object and emplaces the resulting components on the given entity.
		//
		// `componentsJson` is the value of the entity's "components" field — an object whose keys are component type names.
		//
		// Returns true on success, false on a fatal error that should abort the whole load.
		// Non-fatal issues do not abort the load and still return true, for example:
		// - unknown component keys are reported as warnings and skipped
		// - missing optional fields fall back to their defaults
		//
		// `entityNameToIdMap` maps each entity name to its EntityID.
		// If a name is mapped to INVALID_ENTITY_ID in this map, it means that it's ambiguous - multiple entities have that name.
		virtual bool deserializeComponents
		(
			const nlohmann::ordered_json& componentsJson,
			entt::entity entity,
			entt::registry& registry,
			const std::unordered_map<std::string, EntityID>& entityNameToIdMap
		) const = 0;

		// Optional hook called after deserialization is complete (every entity has been created and its components emplaced).
		// Used, for example, to resolve cross-entity references (e.g. Transform2D parent EntityIDs -> entt::entity handles).
		//
		// @param[in] entityIdToEntityMap - A map from each entity's ID to its entt handle
		virtual bool postDeserialize(Scene& scene, const std::unordered_map<EntityID, entt::entity>& entityIdToEntityMap) const { return true; }

		// Builds the JSON array for the scene's entities.
		// Returns true on success, false on error.
		//
		// @param[out] entitiesData - The JSON array of serialized entities will be written here.
		bool serializeEntities(const Scene& scene, const entt::registry& registry, nlohmann::ordered_json& entitiesData) const;

		// Deserializes the entities of a given scene JSON object and directly adds them to the given scene.
		// Returns true on success, false on error.
		//
		// @param[out] entityIdToEntityMap - This map will be filled with each entity's ID and entt handle
		bool deserializeEntities
		(
			const nlohmann::ordered_json& sceneData,
			Scene& scene,
			std::unordered_map<EntityID, entt::entity>& entityIdToEntityMap
		) const;

	private: /* constants */

		// Format version supported by Pekan currently.
		// - Loading a scene file with a higher major version than this is refused.
		// - Loading a scene file with a higher minor version than this is allowed (with a warning).
		// - Exporting a scene produces a file with this version.
		static constexpr FormatVersion FORMAT_VERSION_SUPPORTED = { 1, 0 };
	};

} // namespace Pekan
