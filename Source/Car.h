#pragma once

#include "Globals.h"
#include "box2d/box2d.h"

#include <deque>

class ModulePhysics;
class PhysBody;

// Images of a car (raylib textures). Loaded once (ModuleGame) and shared by the cars that use them
// The body image must look UP (front of the car at the top of the image)
struct CarSkin
{
	Texture2D body = { 0 };
	Texture2D tires[4] = {}; // same order as Car::TireId: front left, front right, rear left, rear right

	bool Load(const char* body_path, const char* front_left, const char* front_right, const char* rear_left, const char* rear_right);
	void Unload();
};

// One moment of a lap, to draw the ghost of the time trial
struct CarSample
{
	float time;     // seconds since the GO
	float x, y;     // center of the chassis (pixels)
	float angle;    // chassis angle (radians)
	float steer;    // angle of the front wheels (degrees)
};


// Top view car: Y grows DOWNWARDS on screen, the car looks to its local -Y (up when angle = 0)
// Positive angles turn clockwise on screen: steering right = positive angle

// One wheel: its own Box2D body joined to the chassis
// The wheel kills its sideways velocity (lateral grip): that is what makes the car turn
class Tire
{
public:
	Tire();

	void Create(ModulePhysics* physics, int x, int y);

	b2Vec2 GetForwardNormal() const;
	b2Vec2 GetRightNormal() const;
	b2Vec2 GetLateralVelocity() const;
	b2Vec2 GetForwardVelocity() const;

	// max_lateral_impulse: past it the wheel slides (skids)
	void UpdateFriction(float max_lateral_impulse);

	// texture NULL (or not loaded): a dark rectangle
	void Draw(const Texture2D* texture) const;

public:
	PhysBody* body;
	bool skidding;
};

class Car
{
public:
	// Wheels, in this order
	enum TireId
	{
		FRONT_LEFT = 0,
		FRONT_RIGHT,
		REAR_LEFT,
		REAR_RIGHT,
		TIRE_COUNT
	};

	// Tuning ---------------------------------------------------------------
	static constexpr float top_speed = 120.0f;          
	static constexpr float engine_acceleration = 20.0f; 
	static constexpr float brake_deceleration = 45.0f;  
	static constexpr float brake_min_speed = 0.0f;     
	static constexpr float max_steer_angle = 22.50f;    // degrees, at speed 0
	static constexpr float min_steer_factor = 0.8f;    // at top_speed only 80% of max_steer_angle
	static constexpr float steer_speed = 180.0f;        // degrees per second the front wheels turn
	static constexpr float front_grip = 60.0f;         // max sideways acceleration the front wheels can hold (m/s^2)
	static constexpr float rear_grip = 80.0f;          // more grip at the back: the car drifts a bit but does not spin
	static constexpr float chassis_density = 0.4f;     // light chassis, heavy wheels: the wheels lead the car
	static constexpr float tire_density = 1.0f;
	static constexpr float wall_speed_factor = 1.0f;   // fang dan
	static constexpr float wall_bounce_speed = 10.0f;   // zhuang ji

	// Drift (hold SPACE) -------------------------------------------------------
	static constexpr float drift_rear_grip_factor = 0.6f;  // the rear wheels keep only 60% of their grip: the back slides out
	static constexpr float drift_steer_factor = 1.25f;     // the front wheels can turn 25% more
	static constexpr float drift_deceleration = 4.0f;      // m/s^2 lost while drifting
	static constexpr float skid_min_slide = 2.0f;          // m/s of sideways speed of a rear wheel to leave a skid mark
	static constexpr int max_skid_marks = 3000;            // old marks are removed

	// Nitro (hold W or UP) -------------------------------------------------------
	static constexpr float nitro_capacity = 100.0f;        // full tank
	static constexpr float nitro_consumption = 25.0f;      // units per second while W is held (full tank = 4 s)
	static constexpr float nitro_acceleration = 25.0f;     // m/s^2 added to the engine while the nitro burns
	static constexpr float nitro_top_speed_factor = 1.15f; // with nitro the car can go 15% over top_speed
	                                                       // (Box2D can not move a body faster than 120 m/s)
	static constexpr float over_speed_deceleration = 10.0f;// m/s^2: over top_speed without nitro, the car slows down to top_speed

	// Skin: in car_body.png the axles are 52% of the image length apart
	// The image is scaled so its axles fall on the wheels (2 * tire_offset_y apart). Width keeps the proportions
	static constexpr float body_sprite_wheelbase = 0.52f;

	// tamaño
	static constexpr int chassis_half_width = 14;
	static constexpr int chassis_half_height = 40;
	static constexpr int tire_half_width = 5;
	static constexpr int tire_half_height = 10;
	static constexpr int tire_offset_x = 20; // from the center of the chassis
	static constexpr int tire_offset_y = 26;

	// skin NULL: the car is drawn with rectangles
	Car(ModulePhysics* physics, int x, int y, const CarSkin* skin = NULL);

	// Read the keyboard and apply the forces
	void Update();

	// Adds a piece of skid mark under each rear wheel that slides
	void UpdateSkidMarks();
	void Draw() const;

	// Transparent copy of the car in a recorded moment (the ghost): only draws, it has no physics body
	static void DrawGhost(const CarSkin* skin, const CarSample& sample, float alpha);

	void Destroy(ModulePhysics* physics);

	void GetPosition(float& x, float& y) const; // pixels
	float GetSpeed() const;                     // m/s, forward
	float GetTotalMass() const;
	bool IsBraking() const { return braking; }
	bool IsDrifting() const { return drifting; }
	bool IsUsingNitro() const { return nitro_active; }
	float GetNitro() const { return nitro; }           // 0 .. nitro_capacity

	// For the items (later): adds nitro, never more than nitro_capacity
	void AddNitro(float amount);

	// True if the body is the chassis or one of the wheels
	bool Owns(const PhysBody* body) const;

	// True if any part of the car touches a static body (the walls)
	// normal: direction from the wall to the car
	bool IsTouchingWall(b2Vec2& normal) const;

	// Strength of a NEW wall crash : speed(m / s) the car had towards the wall just before the impact
	// Returns false if there was no crash since the last call. Reading it clears it
	bool TakeWallImpact(float& impact_speed);



public:
	PhysBody* chassis;
	Tire tires[TIRE_COUNT];
	const CarSkin* skin;

	// Only the front wheels can turn. The rear ones are joints locked at angle 0
	b2RevoluteJoint* front_left_joint;
	b2RevoluteJoint* front_right_joint;

	float steer_angle; // degrees, current angle of the front wheels
	bool braking;
	bool drifting;
	bool drift_ready; // SPACE also starts the race: drifting only works after SPACE was released once

	float nitro;       // what is left in the tank
	bool nitro_active; // burning nitro this frame

	// Skid marks on the floor: small segments left by the rear wheels while they slide
	struct SkidMark
	{
		Vector2 from;
		Vector2 to;
	};
	std::deque<SkidMark> skid_marks;
	Vector2 last_rear_position[2]; // last point of each rear wheel (pixels)
	bool rear_was_sliding[2];

	// Touching a wall in the last Update(). Only a NEW contact cuts the speed:
	// sliding along a wall (or along the steps of a diagonal wall) does not
	bool touching_wall;

	// Velocity of the previous frame (before the physics step slowed the car down)
	// and the crash strength waiting to be read
	b2Vec2 previous_velocity;
	float wall_impact_speed;
};
