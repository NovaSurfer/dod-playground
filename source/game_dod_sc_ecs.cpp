#include "ecs/entity.h"
#include "ecs/entity_manager.h"
#include "game.h"
#include <vector>
#include <string>
#include <math.h>
#include <assert.h>
#include "ecs/ecs.h"
#include "heap_alloc.h"

const int kObjectCount = 1000000;
const int kAvoidCount = 20;



static float RandomFloat01() { return (float)rand() / (float)RAND_MAX; }
static float RandomFloat(float from, float to) { return RandomFloat01() * (to - from) + from; }


// -------------------------------------------------------------------------------------------------
// components we use in our "game". these are all just simple structs with some data.


// 2D position: just x,y coordinates
struct PositionComponent : sc::component<PositionComponent>
{
    float x, y;
};


// Sprite: color, sprite index (in the sprite atlas), and scale for rendering it
struct SpriteComponent : sc::component<SpriteComponent>
{
    float colorR, colorG, colorB;
    int spriteIndex;
    float scale;
};


// World bounds for our "game" logic: x,y minimum & maximum values
struct WorldBoundsComponent : sc::component<WorldBoundsComponent>
{
    float xMin, xMax, yMin, yMax;
};


// Move around with constant velocity. When reached world bounds, reflect back from them.
struct MoveComponent : sc::component<MoveComponent>
{
    float velx, vely;

    void Initialize(float minSpeed, float maxSpeed)
    {
        // random angle
        float angle = RandomFloat01() * 3.1415926f * 2;
        // random movement speed between given min & max
        float speed = RandomFloat(minSpeed, maxSpeed);
        // velocity x & y components
        velx = cosf(angle) * speed;
        vely = sinf(angle) * speed;
    }
};


// -------------------------------------------------------------------------------------------------
// super simple "game entities system", using struct-of-arrays data layout.
// we just have an array for each possible component, and a flags array bit bits indicating
// which components are "present".

// "ID" of a game object is just an index into the scene array.
// typedef size_t EntityID;
// "ID" of a game object is now an sc::entity handle from sc::ecs.
typedef sc::entity EntityID;

/*struct Entities
{
    enum
    {
        kFlagPosition = 1<<0,
        kFlagSprite = 1<<1,
        kFlagWorldBounds = 1<<2,
        kFlagMove = 1<<3,
    };

    // arrays of data; the sizes of all of them are the same. EntityID (just an index)
    // is used to access data for any "object/entity". The "object" itself is nothing
    // more than just an index into these arrays.

    // names of each object
    std::vector<std::string> m_Names;
    // data for all components
    std::vector<PositionComponent> m_Positions;
    std::vector<SpriteComponent> m_Sprites;
    std::vector<WorldBoundsComponent> m_WorldBounds;
    std::vector<MoveComponent> m_Moves;
    // bit flags for every component, indicating whether this object "has it"
    std::vector<int> m_Flags;

    void reserve(size_t n)
    {
        m_Names.reserve(n);
        m_Positions.reserve(n);
        m_Sprites.reserve(n);
        m_WorldBounds.reserve(n);
        m_Moves.reserve(n);
        m_Flags.reserve(n);
    }

    EntityID AddEntity(const std::string&& name)
    {
        EntityID id = m_Names.size();
        m_Names.emplace_back(name);
        m_Positions.push_back(PositionComponent());
        m_Sprites.push_back(SpriteComponent());
        m_WorldBounds.push_back(WorldBoundsComponent());
        m_Moves.push_back(MoveComponent());
        m_Flags.push_back(0);
        return id;
    }
};*/


// The "scene"
//static Entities s_Objects;
// The "scene" is now sc::ecs (created in game_initialize, destroyed in game_destroy)
static sc::heap_alloc* s_Alloc = nullptr;
static sc::entity_manager* s_EntityManager = nullptr;
static sc::ecs* s_Ecs = nullptr;


// -------------------------------------------------------------------------------------------------
// "systems" that we have; they operate on components of game objects


struct MoveSystem
{
    EntityID boundsID; // ID if object with world bounds
    // std::vector<EntityID> entities; // IDs of objects that should be moved
    // objects that should be moved are now all entities with Position & Move components (ecs view)

    // void AddObjectToSystem(EntityID id)
    // {
    //     entities.emplace_back(id);
    // }

    void SetBounds(EntityID id)
    {
        boundsID = id;
    }

    void UpdateSystem(double time, float deltaTime)
    {
        // const WorldBoundsComponent& bounds = s_Objects.m_WorldBounds[boundsID];
        const WorldBoundsComponent bounds = s_Ecs->get_component<WorldBoundsComponent>(boundsID);

        // go through all the objects
        // for (size_t io = 0, no = entities.size(); io != no; ++io)
        for (auto [e, posRef, moveRef] : s_Ecs->view<PositionComponent, MoveComponent>())
        {
            // PositionComponent& pos = s_Objects.m_Positions[io];
            // MoveComponent& move = s_Objects.m_Moves[io];
            PositionComponent& pos = posRef.get();
            MoveComponent& move = moveRef.get();

            // update position based on movement velocity & delta time
            pos.x += move.velx * deltaTime;
            pos.y += move.vely * deltaTime;

            // check against world bounds; put back onto bounds and mirror the velocity component to "bounce" back
            if (pos.x < bounds.xMin)
            {
                move.velx = -move.velx;
                pos.x = bounds.xMin;
            }
            if (pos.x > bounds.xMax)
            {
                move.velx = -move.velx;
                pos.x = bounds.xMax;
            }
            if (pos.y < bounds.yMin)
            {
                move.vely = -move.vely;
                pos.y = bounds.yMin;
            }
            if (pos.y > bounds.yMax)
            {
                move.vely = -move.vely;
                pos.y = bounds.yMax;
            }
        }
    }
};

static MoveSystem s_MoveSystem;



// "Avoidance system" works out interactions between objects that "avoid" and "should be avoided".
// Objects that avoid:
// - when they get closer to things that should be avoided than the given distance, they bounce back,
// - also they take sprite color from the object they just bumped into
struct AvoidanceSystem
{
    // things to be avoided: distances to them, and their IDs
    std::vector<float> avoidDistanceList;
    std::vector<EntityID> avoidList;

    // objects that avoid: their IDs
    std::vector<EntityID> objectList;

    void AddAvoidThisObjectToSystem(EntityID id, float distance)
    {
        avoidList.emplace_back(id);
        avoidDistanceList.emplace_back(distance * distance);
    }

    void AddObjectToSystem(EntityID id)
    {
        objectList.emplace_back(id);
    }

    static float DistanceSq(const PositionComponent& a, const PositionComponent& b)
    {
        float dx = a.x - b.x;
        float dy = a.y - b.y;
        return dx * dx + dy * dy;
    }

    void ResolveCollision(EntityID id, float deltaTime)
    {
        // PositionComponent& pos = s_Objects.m_Positions[id];
        // MoveComponent& move = s_Objects.m_Moves[id];
        PositionComponent& pos = s_Ecs->get_component<PositionComponent>(id);
        MoveComponent& move = s_Ecs->get_component<MoveComponent>(id);

        // flip velocity
        move.velx = -move.velx;
        move.vely = -move.vely;

        // move us out of collision, by moving just a tiny bit more than we'd normally move during a frame
        pos.x += move.velx * deltaTime * 1.1f;
        pos.y += move.vely * deltaTime * 1.1f;
    }

    void UpdateSystem(double time, float deltaTime)
    {
        // go through all the objects
        for (size_t io = 0, no = objectList.size(); io != no; ++io)
        {
            EntityID go = objectList[io];
            // const PositionComponent& myposition = s_Objects.m_Positions[go];
            const PositionComponent& myposition = s_Ecs->get_component<PositionComponent>(go);

            // check each thing in avoid list
            for (size_t ia = 0, na = avoidList.size(); ia != na; ++ia)
            {
                float avDistance = avoidDistanceList[ia];
                EntityID avoid = avoidList[ia];
                // const PositionComponent& avoidposition = s_Objects.m_Positions[avoid];
                const PositionComponent& avoidposition = s_Ecs->get_component<PositionComponent>(avoid);

                // is our position closer to "thing to avoid" position than the avoid distance?
                if (DistanceSq(myposition, avoidposition) < avDistance)
                {
                    ResolveCollision(go, deltaTime);

                    // also make our sprite take the color of the thing we just bumped into
                    // SpriteComponent& avoidSprite = s_Objects.m_Sprites[avoid];
                    // SpriteComponent& mySprite = s_Objects.m_Sprites[go];
                    SpriteComponent& avoidSprite = s_Ecs->get_component<SpriteComponent>(avoid);
                    SpriteComponent& mySprite = s_Ecs->get_component<SpriteComponent>(go);
                    mySprite.colorR = avoidSprite.colorR;
                    mySprite.colorG = avoidSprite.colorG;
                    mySprite.colorB = avoidSprite.colorB;
                }
            }
        }
    }
};

static AvoidanceSystem s_AvoidanceSystem;


// -------------------------------------------------------------------------------------------------
// "the game"

extern "C" void game_initialize(void)
{
    // s_Objects.reserve(1 + kObjectCount + kAvoidCount);
    s_Alloc = new sc::heap_alloc();
    s_EntityManager = new sc::entity_manager(*s_Alloc);
    s_Ecs = new sc::ecs(s_EntityManager, *s_Alloc);

    s_AvoidanceSystem.objectList.reserve(kObjectCount);
    s_AvoidanceSystem.avoidList.reserve(kAvoidCount);
    s_AvoidanceSystem.avoidDistanceList.reserve(kAvoidCount);

    // create "world bounds" object
    //  WorldBoundsComponent bounds;
    //    {
    //    EntityID go = s_Objects.AddEntity("bounds");
    //        s_Objects.m_WorldBounds[go].xMin = -80.0f;
    //        s_Objects.m_WorldBounds[go].xMax =  80.0f;
    //        s_Objects.m_WorldBounds[go].yMin = -50.0f;
    //        s_Objects.m_WorldBounds[go].yMax =  50.0f;
    //        bounds = s_Objects.m_WorldBounds[go];
    //        s_Objects.m_Flags[go] |= Entities::kFlagWorldBounds;
    //    s_MoveSystem.SetBounds(go);
    //    }
    WorldBoundsComponent bounds;
    {
        EntityID go = s_Ecs->create_entity();
        bounds.xMin = -80.0f;
        bounds.xMax = 80.0f;
        bounds.yMin = -50.0f;
        bounds.yMax = 50.0f;
        s_Ecs->add_component(go, bounds);
        s_MoveSystem.SetBounds(go);
    }

    // create regular objects that move
    for (int i = 0; i < kObjectCount; ++i)
    {
        // EntityID go = s_Objects.AddEntity("object");
        EntityID go = s_Ecs->create_entity();

        // position it within world bounds
        //        s_Objects.m_Positions[go].x = RandomFloat(bounds.xMin, bounds.xMax);
        // s_Objects.m_Positions[go].y = RandomFloat(bounds.yMin, bounds.yMax);
        //        s_Objects.m_Flags[go] |= Entities::kFlagPosition;
        PositionComponent pos;
        pos.x = RandomFloat(bounds.xMin, bounds.xMax);
        pos.y = RandomFloat(bounds.yMin, bounds.yMax);
        s_Ecs->add_component(go, pos);

        // setup a sprite for it (random sprite index from first 5), and initial white color
        // s_Objects.m_Sprites[go].colorR = 1.0f;
        // s_Objects.m_Sprites[go].colorG = 1.0f;
        // s_Objects.m_Sprites[go].colorB = 1.0f;
        // s_Objects.m_Sprites[go].spriteIndex = rand() % 5;
        // s_Objects.m_Sprites[go].scale = 1.0f;
        // s_Objects.m_Flags[go] |= Entities::kFlagSprite;
        SpriteComponent sprite;
        sprite.colorR = 1.0f;
        sprite.colorG = 1.0f;
        sprite.colorB = 1.0f;
        sprite.spriteIndex = rand() % 5;
        sprite.scale = 1.0f;
        s_Ecs->add_component(go, sprite);

        // make it move
        //        s_Objects.m_Moves[go].Initialize(0.5f, 0.7f);
        //        s_Objects.m_Flags[go] |= Entities::kFlagMove;
        // s_MoveSystem.AddObjectToSystem(go);
        // (MoveSystem picks it up automatically via Position+Move view)
        MoveComponent move;
        move.Initialize(0.5f, 0.7f);
        s_Ecs->add_component(go, move);

        // make it avoid the bubble things, by adding to the avoidance system
        s_AvoidanceSystem.AddObjectToSystem(go);
    }

    // create objects that should be avoided
    for (int i = 0; i < kAvoidCount; ++i)
    {
        // EntityID go = s_Objects.AddEntity("toavoid");
        EntityID go = s_Ecs->create_entity();

        // position it in small area near center of world bounds
        // s_Objects.m_Positions[go].x = RandomFloat(bounds.xMin, bounds.xMax) * 0.2f;
        // s_Objects.m_Positions[go].y = RandomFloat(bounds.yMin, bounds.yMax) * 0.2f;
        // s_Objects.m_Flags[go] |= Entities::kFlagPosition;
        PositionComponent pos;
        pos.x = RandomFloat(bounds.xMin, bounds.xMax) * 0.2f;
        pos.y = RandomFloat(bounds.yMin, bounds.yMax) * 0.2f;
        s_Ecs->add_component(go, pos);

        // setup a sprite for it (6th one), and a random color
        // s_Objects.m_Sprites[go].colorR = RandomFloat(0.5f, 1.0f);
        // s_Objects.m_Sprites[go].colorG = RandomFloat(0.5f, 1.0f);
        // s_Objects.m_Sprites[go].colorB = RandomFloat(0.5f, 1.0f);
        // s_Objects.m_Sprites[go].spriteIndex = 5;
        // s_Objects.m_Sprites[go].scale = 2.0f;
        // s_Objects.m_Flags[go] |= Entities::kFlagSprite;
        SpriteComponent sprite;
        sprite.colorR = RandomFloat(0.5f, 1.0f);
        sprite.colorG = RandomFloat(0.5f, 1.0f);
        sprite.colorB = RandomFloat(0.5f, 1.0f);
        sprite.spriteIndex = 5;
        sprite.scale = 2.0f;
        s_Ecs->add_component(go, sprite);

        // make it move, slowly
        // s_Objects.m_Moves[go].Initialize(0.1f, 0.2f);
        // s_Objects.m_Flags[go] |= Entities::kFlagMove;
        // s_MoveSystem.AddObjectToSystem(go);
        MoveComponent move;
        move.Initialize(0.1f, 0.2f);
        s_Ecs->add_component(go, move);

        // add to avoidance this as "Avoid This" object
        s_AvoidanceSystem.AddAvoidThisObjectToSystem(go, 1.3f);
    }
}

extern "C" void game_destroy(void)
{
    delete s_Ecs;
    delete s_EntityManager;
    delete s_Alloc;
    s_Ecs = nullptr;
    s_EntityManager = nullptr;
    s_Alloc = nullptr;
}


extern "C" int game_update(sprite_data_t* data, double time, float deltaTime)
{
    int objectCount = 0;

    // update object systems
    s_MoveSystem.UpdateSystem(time, deltaTime);
    s_AvoidanceSystem.UpdateSystem(time, deltaTime);

    // go through all objects
    // for (size_t i = 0, n = s_Objects.m_Flags.size(); i != n; ++i)
    // (now: go through all entities that have Position & Sprite, via ecs view)
    // Using a smaller global scale "zooms out" the rendering, so to speak.
    float globalScale = 0.05f;
    for (auto [e, posRef, spriteRef] : s_Ecs->view<PositionComponent, SpriteComponent>())
    {
        // For objects that have a Position & Sprite on them: write out
        // their data into destination buffer that will be rendered later on.
        //
        // if ((s_Objects.m_Flags[i] & Entities::kFlagPosition) && (s_Objects.m_Flags[i] & Entities::kFlagSprite))
        {
            sprite_data_t& spr = data[objectCount++];
            // const PositionComponent& pos = s_Objects.m_Positions[i];
            const PositionComponent& pos = posRef.get();
            spr.posX = pos.x * globalScale;
            spr.posY = pos.y * globalScale;
            // const SpriteComponent& sprite = s_Objects.m_Sprites[i];
            const SpriteComponent& sprite = spriteRef.get();
            spr.scale = sprite.scale * globalScale;
            spr.colR = sprite.colorR;
            spr.colG = sprite.colorG;
            spr.colB = sprite.colorB;
            spr.sprite = (float)sprite.spriteIndex;
        }
    }
    return objectCount;
}
