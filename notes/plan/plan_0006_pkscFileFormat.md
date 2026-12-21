# Pekan Scene File Format (.pksc)

## Overview

The `.pksc` (Pekan Scene) format is a JSON-based file format for saving and loading Pekan scenes. It captures an ECS snapshot - what entities exist, which components each entity has, and all component data.

**Goals:**

- Human-readable and hand-editable (plain JSON, meaningful field names, 4-space indentation)
- Versioned (`formatVersion` field for future migration)
- Support for different scene types (`sceneType` field — `"scene2d"` now, `"scene3d"` later, etc.)
- Stable entity identity via a Pekan-specific EntityID, not entt internals

---

## EntityID

`entt::entity` values are internal handles — they get recycled, don't survive save/load, and are meaningless outside their registry. We need a stable identifier that persists in files and is usable for cross-entity references (e.g., parent-child relationships).

**EntityID type** — a typed alias in `src/Core/Entity/EntityID.h`:

```cpp
namespace Pekan
{
    using EntityID = uint32_t;
    constexpr EntityID INVALID_ENTITY_ID = 0;
    constexpr EntityID MIN_ENTITY_ID = 1;
    constexpr EntityID MAX_ENTITY_ID = std::numeric_limits<EntityID>::max();
}
```

Use `EntityID` (not `uint32_t`) everywhere so the underlying type can change later without touching call sites. Valid entity IDs are integers in the inclusive range [`MIN_ENTITY_ID`, `MAX_ENTITY_ID`]; `INVALID_ENTITY_ID` is reserved to mean no entity.

**Two separate components in Core** — `id` is infrastructure, `name` is user-facing; they have different lifetimes and access patterns:

```cpp
// Core/Entity/EntityIDComponent.h
struct EntityIDComponent
{
    EntityID id = INVALID_ENTITY_ID;
};

// Core/Entity/NameComponent.h
struct NameComponent
{
    std::string name;
};
```

`EntityIDComponent` is attached automatically to every entity. `NameComponent` is optional — it is attached only when an entity has a name. A name must be a non-empty string; an empty string is not a valid name. In a `.pksc` file, an omitted `name` field or an explicit `"name": null` means that the entity is unnamed and has no `NameComponent`. Names have no engine-side behavior, don't need to be unique, and exist purely for readability in `.pksc` files and in the Editor.

`Scene` gains a counter member `EntityID m_nextEntityId = MIN_ENTITY_ID`. Every call to `createEntity()` emplaces `EntityIDComponent` with the current counter value and increments it. `INVALID_ENTITY_ID` is never assigned.

`Scene` also gets a **private** `createEntity(EntityID entityId)` overload for deserialization. This overload emplaces `EntityIDComponent` with the given ID (instead of auto-incrementing). During deserialization, `SceneSerializer` sets `m_nextEntityId` via a private `setNextEntityId()` helper.

`createEntity()` and `disableEntity()` remain **protected**. Deserialization-only helpers (`createEntity(EntityID)` and `setNextEntityId(EntityID)`) are **private**. `Scene` declares `SceneSerializer` as a friend class so the serializer can call these scene-management methods without exposing entity-mutation methods to arbitrary callers.

---

## File Format Specification

### Top-level structure

```json
{
    "formatVersion": { "major": 1, "minor": 0 },
    "sceneType": "scene2d",
    "settings": { },
    "entities": [ ... ]
}
```

- `formatVersion` — `{ "major": int, "minor": int }`, starts at `{1, 0}`.
  - **Major** bump = breaking change. Loader refuses if file's major > supported.
  - **Minor** bump = additive change (e.g. new optional fields/components). Older engines log warnings on unknowns and still load.
- `sceneType` — string identifying the scene type. Determines which component types are valid. Currently support only `"scene2d"`.
- `settings` — optional object for scene-global state (e.g. clear color, physics gravity, post-processing stack). Keys are scene-type-specific. Missing or empty is valid. No settings are defined for `"scene2d"` in the MVP — the field exists to reserve the slot.
- `entities` — JSON array. Each element is one entity. Order does not matter — entities are identified by their `id`, not by index.

### Entity structure

```json
{
    "id": 1,
    "name": "red_rectangle",
    "enabled": true,
    "components": {
        "Transform2D": { ... },
        "RectangleGeometry": { ... },
        "SolidColorMaterial": { ... }
    }
}
```

- `id` — the entity's EntityID. Must be an integer in the inclusive range [`MIN_ENTITY_ID`, `MAX_ENTITY_ID`] and unique within the file. Negative, zero, out-of-range, and non-integer values are invalid and cause loading to fail.
- `name` — optional non-empty string or `null`. A non-empty string attaches a `NameComponent` to the entity. An empty string is invalid and causes loading to fail. An omitted field or `null` means that the entity is unnamed and has no `NameComponent`. Names are not required to be unique.
- `enabled` — optional, defaults to `true`. When `false`, the entity gets a `DisabledComponent`.
- `components` — object whose keys are component type names. Which keys are valid depends on `sceneType`.

### Entity references

When a component can reference another entity (e.g., `TransformComponent2D::parent`), the reference field may be omitted to mean no entity. When present, its value may be:

- an integer within the valid `EntityID` range — the target's `EntityID`; a negative, zero, out-of-range, or non-integer numeric value is invalid and causes loading to fail
- a non-empty string — the target's `name` (resolved in a pre-pass to exactly one `EntityID`; if empty, not found, or ambiguous due to duplicate names, that's an error and load fails)
- `null` — no referenced entity (for `parent`, this means that the entity has no parent)

```json
"parent": 1               // by ID — what the Editor writes for non-null parents
"parent": "main_camera"   // by name — convenience for hand-authoring
"parent": null
```

The Editor omits the `parent` field when there is no parent, otherwise it writes a numeric ID. Name references exist purely as an authoring convenience. On deserialization, both a missing `parent` field and an explicit `"parent": null` mean that the entity has no parent. This is separate from whether an entity itself is named: an unnamed entity is represented by omitting its `name` field or setting `"name": null`, and it can still be referenced by its EntityID. A lookup table (EntityID → entt::entity) is built and used to resolve non-null references.

### Scene2D component mappings

The 10 component types valid for `"scene2d"`, matching the Editor's current component list:


| JSON key             | C++ type                      | JSON fields                                                                                                     |
| -------------------- | ----------------------------- | --------------------------------------------------------------------------------------------------------------- |
| `Transform2D`        | `TransformComponent2D`        | `position` [x,y], `rotation`, `scaleFactor` [x,y], `parent` (optional; EntityID, name, or null; defaults to null) |
| `Sprite`             | `SpriteComponent`             | `width`, `height`, `texturePath` (string or null), `textureCoordinatesMin` [x,y], `textureCoordinatesMax` [x,y] |
| `RectangleGeometry`  | `RectangleGeometryComponent`  | `width`, `height`                                                                                               |
| `CircleGeometry`     | `CircleGeometryComponent`     | `radius`, `segmentsCount`                                                                                       |
| `TriangleGeometry`   | `TriangleGeometryComponent`   | `pointA` [x,y], `pointB` [x,y], `pointC` [x,y]                                                                  |
| `PolygonGeometry`    | `PolygonGeometryComponent`    | `vertexPositions` (array of [x,y])                                                                              |
| `LineGeometry`       | `LineGeometryComponent`       | `pointA` [x,y], `pointB` [x,y], `thickness`                                                                     |
| `SolidColorMaterial` | `SolidColorMaterialComponent` | `color` [r,g,b,a]                                                                                               |
| `Line`               | `LineComponent`               | `pointA` [x,y], `pointB` [x,y], `color` [r,g,b,a]                                                               |
| `Camera2D`           | `CameraComponent2D`           | `size` [x,y], `position` [x,y], `rotation`, `zoomLevel`, `isPrimary`, `isControllable`                          |


**Conventions:**

- `glm::vec2` → JSON array `[x, y]`
- `glm::vec4` / color → JSON array `[r, g, b, a]`

**Sprite textures:** We want an MVP for now so `texturePath` will always be `null` because the Editor doesn't have a texture picker and `Texture2D` doesn't store its source path. Real texture support will come later. Dimensions and UVs can be saved and loaded normally.

### Full example

```json
{
    "formatVersion": { "major": 1, "minor": 0 },
    "sceneType": "scene2d",
    "settings": {},
    "entities": [
        {
            "id": 1,
            "name": "red_rectangle",
            "components": {
                "Transform2D": {
                    "position": [0.0, 5.0],
                    "rotation": 0.0,
                    "scaleFactor": [1.0, 1.0]
                },
                "RectangleGeometry": {
                    "width": 2.0,
                    "height": 1.0
                },
                "SolidColorMaterial": {
                    "color": [1.0, 0.0, 0.0, 1.0]
                }
            }
        },
        {
            "id": 2,
            "name": "blue_circle",
            "enabled": false,
            "components": {
                "Transform2D": {
                    "position": [3.0, 2.0],
                    "rotation": 0.0,
                    "scaleFactor": [0.5, 0.5],
                    "parent": 1
                },
                "CircleGeometry": {
                    "radius": 0.5,
                    "segmentsCount": 32
                },
                "SolidColorMaterial": {
                    "color": [0.2, 0.6, 1.0, 1.0]
                }
            }
        },
        {
            "id": 3,
            "name": "main_camera",
            "components": {
                "Camera2D": {
                    "size": [16.0, 9.0],
                    "position": [0.0, 0.0],
                    "rotation": 0.0,
                    "zoomLevel": 1.0,
                    "isPrimary": true,
                    "isControllable": true
                }
            }
        }
    ]
}
```

---

## Serializer Architecture

Two layers — a generic base and scene-type-specific subclasses:

**SceneSerializer (base class, in Core)**
Handles everything common to all scene types:

- Reading/writing the top structure (`formatVersion`, `sceneType`, `entities`)
- Creating entities via `scene.createEntity(entityId)`, disabling via `scene.disableEntity()`
- Reading entity data (`id`, enabled status) through `scene.getRegistry()` and `scene.getEntities()`
- Delegating component (de)serialization to virtual hooks

`Scene` declares `SceneSerializer` as a friend so the serializer can use non-public scene-management methods. It does not modify internal data like `m_entities` or `m_nextEntityId` directly. Component data is handled through `scene.getRegistry()`, which is normal ECS usage.

Lives in Core alongside `Scene`. Core gains the JSON library as a dependency. Has no knowledge of Renderer2D.

**Scene2DSerializer (subclass, in Renderer2D)**
Handles `"scene2d"` specifics:

- (De)serializes all 10 Renderer2D component types
- Resolves Transform2D parent references in a post-deserialization pass (two-pass: create all entities first, then resolve EntityID → entt::entity for parent fields)

This extends naturally — a future `Scene3DSerializer` goes in a Renderer3D module with its own component types. The base format and Editor infrastructure stay the same.

**Error handling on load:**

- Malformed JSON that fails to parse (invalid syntax, invalid UTF-8, or a number too large to be represented as a `double`) → error, refuse to load.
- Top-level JSON value that is not an object → error, refuse to load.
- Missing, non-string, or unknown `sceneType` → error, refuse to load
- Unknown component keys → warning, skip
- Unknown fields inside known components → warning, skip
- Missing `entities` field, or an `entities` value that is not an array → error, refuse to load.
- An element of `entities` that is not an object → error, refuse to load.
- Missing entity ID, or invalid entity ID value (negative, zero, greater than `MAX_ENTITY_ID`, or non-integer) → error, refuse to load.
- An entity with ID `MAX_ENTITY_ID` → error, refuse to load. The ID itself is valid, but the scene's next-EntityID counter cannot be set past it, so the loaded scene would be unable to create new entities.
- Empty-string entity name, or a `name` value that is neither a string nor null → error, refuse to load. A null entity name is valid and means that the entity is unnamed.
- An `enabled` value that is not a boolean → error, refuse to load.
- Missing `components` field, or a `components` value that is not an object → error, refuse to load.
- A known component whose value is not an object → error, refuse to load.
- A known component field whose value has the wrong type or shape → error, refuse to load. Scalar number fields must be numbers (`segmentsCount` must be an integer), `[x,y]` fields must be arrays of exactly 2 numbers, `[r,g,b,a]` fields must be arrays of exactly 4 numbers, `vertexPositions` must be an array of `[x,y]` arrays, boolean fields must be booleans, and `texturePath` must be a string or null.
- A known component field whose number does not fit its C++ type (a float field or vector element outside `float` range, or a `segmentsCount` outside `int` range) → error, refuse to load.
- Invalid numeric parent value (negative, zero, greater than the maximum `EntityID`, or non-integer) → error, refuse to load.
- A `parent` value that is not a number, a string, or null (a boolean, an array, or an object) → error, refuse to load.
- Valid parent EntityID that is not found → warning, set to null.
- Invalid parent name reference (empty / not found / ambiguous because of duplicate names) → error, refuse to load.
- Transform2D parent resolves to an entity without a Transform2D → error, refuse to load.
- Parent cycle (including self-parenting) → log an error with the EntityIDs in the cycle (e.g. `7 → 12 → 4 → 7`) and refuse to load the scene.
- Missing component fields → use C++ struct defaults
- Missing `formatVersion` field, or a `formatVersion` value that is not an object, is missing `major` or `minor`, or has a non-integer `major` or `minor` → error, refuse to load.
- `formatVersion.major` higher than supported → error, refuse to load. `formatVersion.minor` higher than supported → load normally (unknown components/fields already warn and skip).
- Duplicate EntityIDs → error. Do not silently generate replacement IDs, because references to that duplicated ID would become ambiguous.

---

## Development Plan

### Step 1 — Add nlohmann/json dependency

Download `json.hpp` from the nlohmann/json GitHub release into `dep/json/json.hpp`. Create a `dep/json/CMakeLists.txt` with an INTERFACE library target. Wire it in the root `CMakeLists.txt` with `add_subdirectory(dep/json)`. This matches how other deps (glfw, glad, glm, imgui) are already vendored.

### Step 2 — EntityID types + Scene changes

Create:

- `src/Core/Entity/EntityID.h` — `using EntityID = uint32_t;` plus `INVALID_ENTITY_ID`, `MIN_ENTITY_ID`, and `MAX_ENTITY_ID` constants
- `src/Core/Entity/EntityIDComponent.h` — `struct EntityIDComponent { EntityID id = INVALID_ENTITY_ID; };`
- `src/Core/Entity/NameComponent.h` — `struct NameComponent { std::string name; };`

Modify `Scene`:

- Add `EntityID m_nextEntityId = MIN_ENTITY_ID` member
- In `createEntity()`, emplace `EntityIDComponent{m_nextEntityId++}` on the new entity
- Add a private `createEntity(EntityID entityId)` overload that emplaces `EntityIDComponent` with the given ID and appends to `m_entities` — but does **not** touch `m_nextEntityId`. Used by deserialization.
- Add `friend class SceneSerializer;` so the serializer can call private/protected scene-management methods (`createEntity(EntityID)`, `setNextEntityId(EntityID)`, `createEntity()`, `disableEntity()`) without making them public.
- Add a protected `clear()` method — clears the registry, clears `m_entities`, and resets `m_nextEntityId = MIN_ENTITY_ID`. Single entry point for wiping a scene.
- Add a private `setNextEntityId(EntityID id)` method — used only by `SceneSerializer` after deserialization to resume the counter from `max(loaded IDs) + 1`.
- Add a protected `adoptFrom(Scene&& other)` method that move-assigns `other.m_registry`, `other.m_entities`, and `other.m_nextEntityId` into `*this`. Used by transactional load in Step 5.
- Update the Editor to use `EntityID` (not raw `entt::entity`) for any persistent selection state, and display `EntityIDComponent::id` + `NameComponent::name` (when present) in the entity list.

After this step, every entity automatically has a stable ID. The Editor works exactly as before.

### Step 3 — SceneSerializer base class (in Core)

Create `src/Core/SceneSerializer.h` and `.cpp`. Add them to Core's source list in the root `CMakeLists.txt` and link the JSON library to Core.

The base class must provide:

- `serialize(const Scene&)` → JSON string. Builds the top-level structure (including `formatVersion` as `{ "major", "minor" }` and an empty `settings` object). Iterates `scene.getEntities()`, reads `EntityIDComponent`, `NameComponent` (when present), and `DisabledComponent` from `scene.getRegistry()`, calls virtual `serializeComponents(entity, scene.getRegistry())` for each entity. Writes `name` only when a `NameComponent` containing a non-empty name is present; omits `enabled` when true (default).
- `deserialize(Scene&, json)` → requires an empty destination scene. If it already contains entities, log an error and return `false` before parsing the file or changing the scene. Parses JSON, validates `sceneType` and `formatVersion.major` (refuses on major > supported; accepts higher minor with a warning), validates every entity ID as an integer within [`MIN_ENTITY_ID`, `MAX_ENTITY_ID`], validates every present `"name"` field as either `null` or a non-empty string, then builds a `name → EntityID` lookup from all named entities before component deserialization begins. A unique name maps to its EntityID; a duplicate name maps to `INVALID_ENTITY_ID` to mark it as ambiguous; a missing key means that no entity has that name. For each entity: calls `scene.createEntity(entityId)`, emplaces `NameComponent` if `"name"` contains a non-empty string, calls `scene.disableEntity()` if `enabled` is false, calls virtual `deserializeComponents(componentsJson, entity, scene.getRegistry(), entityNameToIdMap)` and aborts the load if it returns `false`. After all entities are created, calls virtual `postDeserialize(scene)`, then `scene.setNextEntityId(maxLoadedEntityId + 1)`. Logs errors and warnings directly via `PK_LOG_ERROR` / `PK_LOG_WARNING`. Returns `bool` — `false` on fatal errors (unknown sceneType, unsupported major, invalid or duplicate EntityIDs, malformed JSON, invalid entity name values such as empty strings, invalid parent name references), `true` on success.
- Pure virtual hooks: `getSceneType()`, `serializeComponents(entity, registry)`, and `deserializeComponents(componentsJson, entity, registry, entityNameToIdMap)` → `bool` (returns `false` on a fatal error that should abort the load, e.g. an invalid parent name reference; non-fatal issues such as unknown component keys are warnings and still return `true`). Optional virtual: `postDeserialize(scene)`.

### Step 4 — Scene2DSerializer

Create `src/Renderer2D/Scene2DSerializer.h` and `.cpp`. Add them to `src/Renderer2D/CMakeLists.txt`. Renderer2D already depends on Core (through Graphics), so `SceneSerializer` and the JSON library are available — no extra link needed.

Implement:

- `preSerialize(scene)` — check that each non-null Transform2D parent has a Transform2D, then check for parent cycles. On the first cycle, include its EntityID chain in the error. If validation fails, log an error and return `false`, so `SceneSerializer::serialize()` returns an empty string.
- `serializeComponents(entity, registry)` — for each of the 10 types (in the fixed order from the component mappings table), call `registry.try_get<T>(entity)`, write JSON if present. For a non-null Transform2D parent, look up the parent entity's `EntityIDComponent` and write its ID; omit the `parent` field when the parent is null. Entities are serialized in `scene.getEntities()` vector order. This fixed ordering for both entities and component keys ensures deterministic output — re-saving an unchanged scene produces identical JSON.
- `deserializeComponents(componentsJson, entity, registry, entityNameToIdMap)` — for each key in the `components` object, default-construct the component, override fields from JSON, and emplace it on the entity. For Transform2D, treat a missing `parent` as null; when present, accept it as an integer EntityID, non-empty string (resolved via `entityNameToIdMap`), or null. A numeric parent must be an integer within the valid `EntityID` range; negative, zero, out-of-range, and non-integer numeric values are fatal errors. An empty referenced name is invalid, a non-empty referenced name missing from the map is not found, and a name mapped to `INVALID_ENTITY_ID` is ambiguous; all three cases are errors and fail the load, while duplicate names that are never referenced are allowed. Store a raw parent EntityID temporarily for non-null references while leaving the component's `parent` as `entt::null`. Returns `false` to abort the load on a fatal error; unknown component keys are warnings + skip and still return `true`.
- `postDeserialize(scene)` — build an EntityID→entt::entity map from `scene.getEntities()` + `scene.getRegistry()`, iterate all `TransformComponent2D` instances and resolve parent EntityIDs to actual `entt::entity` handles. Use the same parent validation as on save, including a single DFS over the parent graph (visited + in-stack sets). On the first cycle, log its EntityID chain and return `false` to abort the load.

### Step 5 — Editor integration

**EditorScene** — add two methods:

- `saveToFile(path)` — create `Scene2DSerializer`, call `serialize(*this)` (abort the save if it returns an empty string), write the result via `FileUtils::writeStringToTextFile()`.
- `loadFromFile(path)` — **transactional**: the live scene is never mutated until the file is fully parsed.
  1. Read the file via `FileUtils::readTextFileToString()`.
  2. Construct a staging `EditorScene` locally.
  3. Call `deserialize(staging, json)`. On `false`, log and return — the live scene is untouched.
  4. On success: call `this->clear()`, then `this->adoptFrom(std::move(staging))`.

**Editor menu bar**

Save and Load apply to the whole scene, so they belong in the Editor's main menu bar. For now, use ImGui directly in the Editor without adding a menu bar abstraction to the GUI module.

1. Use `ImGui::BeginMainMenuBar()` to show a menu bar at the top of the Editor with a single **File** menu containing **Save** and **Load**.
2. **File → Save** opens the native Save dialog. When the user confirms the destination for the `.pksc` file, call `EditorScene::saveToFile(path)`.
3. **File → Load** opens the native Open dialog. When the user selects a `.pksc` file and confirms, call `EditorScene::loadFromFile(path)`.

If the user cancels either dialog, skip the operation and leave the scene and selection unchanged.

**EntitiesGUIWindow**

- Store the selected entity's `EntityID` in place of `m_selectedEntityIndex`.
- After a successful load, refresh the entity list and synchronize the selection with `EntityPropertiesGUIWindow`.

**EntityPropertiesGUIWindow**

- Add a text input for editing the selected entity's name.
- Add or update `NameComponent` when the user enters a non-empty name, and remove it when the user clears the input.
- Refresh the corresponding label in the entity list when the name changes.

### Step 6 — Test and polish

- Build a scene in the Editor → **File → Save** → choose a destination in the native Save dialog → inspect the `.pksc` file
- Hand-edit the `.pksc` file → **File → Load** → select it in the native Open dialog → verify that the scene and entity list reflect the edits and both GUI windows agree on the selection
- Cancel each dialog and verify that no file is written and the scene and selection stay unchanged.
- Test edge cases: empty scene, disabled entities, negative/zero/out-of-range/non-integer entity IDs, duplicate entity IDs, omitted and explicitly null entity names, invalid empty-string entity names, parent-child chains, missing and explicitly null parents, nonexistent parent IDs, self-parenting and multi-entity parent cycles, negative/zero/out-of-range/non-integer numeric parent values, missing component fields, unknown fields inside known components, empty parent name references
- Re-save a loaded scene and compare output — should be identical

---

## Files Summary

**New:**

- `dep/json/json.hpp` + `CMakeLists.txt`
- `src/Core/Entity/EntityID.h`
- `src/Core/Entity/EntityIDComponent.h`
- `src/Core/Entity/NameComponent.h`
- `src/Core/SceneSerializer.h` + `SceneSerializer.cpp`
- `src/Renderer2D/Scene2DSerializer.h` + `Scene2DSerializer.cpp`

**Modified:**

- `CMakeLists.txt` (root) — add dep/json subdir, add Core sources (`EntityID.h`, `EntityIDComponent.h`, `NameComponent.h`, `SceneSerializer.h`/`.cpp`), link JSON library to Core
- `src/Core/Scene.h` / `.cpp` — add `m_nextEntityId`, emplace `EntityIDComponent` in `createEntity()`, add private `createEntity(EntityID)` overload, add private `setNextEntityId(EntityID)`, add `friend class SceneSerializer`, add protected `clear()` and `adoptFrom(Scene&&)`
- `src/Renderer2D/CMakeLists.txt` — add Scene2DSerializer sources
- `src/Editor/EditorScene.h` / `.cpp` — add `saveToFile()` and transactional `loadFromFile()`
- `src/Editor/CMakeLists.txt` — link the Editor against `imgui` for the main menu bar
- `src/Editor/` — add the File menu and connect the native Save and Open dialogs to `EditorScene`
- `src/Editor/EntitiesGUIWindow.h` / `.cpp` — store selection as `EntityID`, show names (with ID fallback) and refresh the list and selection after a successful load
- `src/Editor/EntityPropertiesGUIWindow.h` / `.cpp` — show the selected `EntityID` and add a text input for editing the name (adds/removes `NameComponent`)

---

## Future Extensions (out of scope)

- Sprite texture path tracking and loading
- Scene metadata (name, author, etc.)
- Serializer registry/factory for runtime scene type dispatch
- Undo/redo integration
- Harden the JSON boundary — wrap all `nlohmann::json` access in try/catch, use `value()`/`contains()` instead of `operator[]` for reads, configure float precision for round-trip stability, enable `ignore_comments`, enforce UTF-8-no-BOM + LF + trailing newline on write, and keep `nlohmann::json` out of public headers (pimpl or opaque `Writer`/`Reader` interface) so a binary transport can be added later.
- Component registration system — each component module registers its JSON key, C++ type, and (de)serialize functions with a global registry; `Scene2DSerializer` iterates the registry in registration order instead of hardcoding the 10 types. Adding a component becomes a one-file change colocated with the component itself.

