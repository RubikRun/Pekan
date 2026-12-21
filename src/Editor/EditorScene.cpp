#include "EditorScene.h"

#include "RenderState.h"
#include "PekanLogger.h"

#include "TransformComponent2D.h"
#include "SpriteComponent.h"
#include "CameraComponent2D.h"
#include "LineComponent.h"
#include "SolidColorMaterialComponent.h"
#include "RectangleGeometryComponent.h"
#include "CircleGeometryComponent.h"
#include "TriangleGeometryComponent.h"
#include "PolygonGeometryComponent.h"
#include "LineGeometryComponent.h"

#include "Scene2DSerializer.h"
#include "Utils/FileUtils.h"

// TODO: remove; temporary
#include "imgui.h"

using namespace Pekan::Renderer2D;
using namespace Pekan::Graphics;
using namespace Pekan;

namespace Pekan
{
namespace Editor
{

	// Names of component types supported in the editor
	//
	// NOTE: Ordering and number of component types must match with addComponent() function
	static const std::vector<std::string> s_componentTypesNames =
	{
		"Transform2D",
		"Sprite",
		"RectangleGeometry",
		"CircleGeometry",
		"TriangleGeometry",
		"PolygonGeometry",
		"LineGeometry",
		"SolidColorMaterial",
		"Line",
		"Camera2D"
	};

	bool EditorScene::_init()
	{
		RenderState::enableMultisampleAntiAliasing();
		RenderState::enableBlending();
		RenderState::setBlendFunction(BlendFactor::SrcAlpha, BlendFactor::OneMinusSrcAlpha);

		return true;
	}

	void EditorScene::_exit()
	{
	}

	void EditorScene::update(double deltaTime)
	{
	}

	void EditorScene::_render() const
	{
		if (ImGui::BeginMainMenuBar())
		{
			if (ImGui::BeginMenu("File"))
			{
				if (ImGui::MenuItem("Save"))
				{
					PK_LOG_INFO("The user selected Save", "dev");
				}
				if (ImGui::MenuItem("Load"))
				{
					PK_LOG_INFO("The user selected Load", "dev");
				}

				ImGui::EndMenu();
			}

			ImGui::EndMainMenuBar();
		}
	}

	void EditorScene::addEntity()
	{
		createEntity();
	}

	void EditorScene::enableEntity(entt::entity entity)
	{
		Scene::enableEntity(entity);
	}

	void EditorScene::disableEntity(entt::entity entity)
	{
		Scene::disableEntity(entity);
	}

	const std::vector<std::string>& EditorScene::getComponentTypesNames()
	{
		return s_componentTypesNames;
	}

	bool EditorScene::saveToFile(const std::string& pkscFilepath) const
	{
		// Serialize the scene to a JSON string
		const Scene2DSerializer sceneSerializer;
		const std::string sceneJson = sceneSerializer.serialize(*this);
		if (sceneJson.empty())
		{
			PK_LOG_ERROR("Failed to serialize editor's scene when trying to save it to file.", "Pekan");
			return false;
		}

		// Write the JSON scene to the .pksc file.
		if (!FileUtils::writeStringToTextFileAtomically(pkscFilepath.c_str(), sceneJson.c_str()))
		{
			PK_LOG_ERROR("Failed to write editor's scene to file", "Pekan");
			return false;
		}

		return true;
	}

	bool EditorScene::loadFromFile(const std::string& pkscFilepath)
	{
		// Read the scene JSON as a string from the .pksc file
		std::string sceneJson;
		if (!FileUtils::readTextFileToString(pkscFilepath.c_str(), sceneJson))
		{
			PK_LOG_ERROR("Failed to read editor's scene from file: " << pkscFilepath, "Pekan");
			return false;
		}

		// Deserialize the JSON string to a temporary staging scene
		const Scene2DSerializer sceneSerializer;
		EditorScene stagingScene(m_application);
		if (!sceneSerializer.deserialize(sceneJson, stagingScene))
		{
			PK_LOG_ERROR("Failed to deserialize a scene from a file to load in the editor.", "Pekan");
			return false;
		}

		// If the JSON string was successfully deserialized into the staging scene
		// we want to clear the real editor scene and move the staging scene in its place.
		clear();
		adoptFrom(std::move(stagingScene));

		return true;
	}

	// Adds a component of the given type to a given entity if it doesn't already have that component
	template<typename ComponentType>
	void addComponentOfType(entt::registry& registry, entt::entity entity, int componentTypeIndex)
	{
		if (registry.all_of<ComponentType>(entity))
		{
			PK_LOG_WARNING("Entity " + std::to_string(uint32_t(entity)) + " already has component of type " + s_componentTypesNames[componentTypeIndex] + ".", "Pekan");
			return;
		}

		registry.emplace<ComponentType>(entity);
	}

	void EditorScene::addComponent(entt::entity entity, int componentTypeIndex)
	{
		switch (componentTypeIndex)
		{
			case 0: addComponentOfType<TransformComponent2D>(m_registry, entity, componentTypeIndex); break;
			case 1: addComponentOfType<SpriteComponent>(m_registry, entity, componentTypeIndex); break;
			case 2: addComponentOfType<RectangleGeometryComponent>(m_registry, entity, componentTypeIndex); break;
			case 3: addComponentOfType<CircleGeometryComponent>(m_registry, entity, componentTypeIndex); break;
			case 4: addComponentOfType<TriangleGeometryComponent>(m_registry, entity, componentTypeIndex); break;
			case 5: addComponentOfType<PolygonGeometryComponent>(m_registry, entity, componentTypeIndex); break;
			case 6: addComponentOfType<LineGeometryComponent>(m_registry, entity, componentTypeIndex); break;
			case 7: addComponentOfType<SolidColorMaterialComponent>(m_registry, entity, componentTypeIndex); break;
			case 8: addComponentOfType<LineComponent>(m_registry, entity, componentTypeIndex); break;
			case 9: addComponentOfType<CameraComponent2D>(m_registry, entity, componentTypeIndex); break;
			default:
				PK_LOG_ERROR("Invalid component type index: " + std::to_string(componentTypeIndex), "Pekan");
				break;
		}
	}

} // namespace Editor
} // namespace Pekan
