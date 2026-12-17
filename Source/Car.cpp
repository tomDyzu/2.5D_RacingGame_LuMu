#include "Car.h"
#include "ModulePhysics.h"

#include <math.h>

// Helpers -----------------------------------------------------------------

// Local point of a body (pixels) -> world point (pixels, float)
static Vector2 LocalToWorld(const b2Body* body, float local_x, float local_y)
{
	b2Vec2 p = body->GetWorldPoint(b2Vec2(PIXEL_TO_METERS(local_x), PIXEL_TO_METERS(local_y)));
	return Vector2{ p.x * PIXELS_PER_METER, p.y * PIXELS_PER_METER };
}

// Rectangle centered at a local point of a body, rotated with the body
static void DrawBodyRectangle(const b2Body* body, float local_x, float local_y, float width, float height, Color color)
{
	Vector2 p = LocalToWorld(body, local_x, local_y);
	Rectangle rec = { p.x, p.y, width, height };
	Vector2 origin = { width / 2.0f, height / 2.0f };
	DrawRectanglePro(rec, origin, body->GetAngle() * RAD2DEG, color);
}

// Tire --------------------------------------------------------------------

Tire::Tire() : body(NULL), skidding(false)
{
}

void Tire::Create(ModulePhysics* physics, int x, int y)
{
	body = physics->CreateRectangle(x, y, Car::tire_half_width, Car::tire_half_height, Car::tire_density);
}

// The car looks to its local -Y
b2Vec2 Tire::GetForwardNormal() const
{
	return body->body->GetWorldVector(b2Vec2(0.0f, -1.0f));
}

b2Vec2 Tire::GetRightNormal() const
{
	return body->body->GetWorldVector(b2Vec2(1.0f, 0.0f));
}

// Part of the velocity that goes sideways
b2Vec2 Tire::GetLateralVelocity() const
{
	b2Vec2 right = GetRightNormal();
	return b2Dot(right, body->body->GetLinearVelocity()) * right;
}

// Part of the velocity that goes where the wheel looks
b2Vec2 Tire::GetForwardVelocity() const
{
	b2Vec2 forward = GetForwardNormal();
	return b2Dot(forward, body->body->GetLinearVelocity()) * forward;
}

void Tire::UpdateFriction(float max_lateral_impulse)
{
	b2Body* b = body->body;

	// A wheel rolls forward but does not want to move sideways:
	// impulse that cancels the lateral velocity (J = m * dv)
	b2Vec2 impulse = b->GetMass() * -GetLateralVelocity();

	// Too much sideways speed: the wheel loses grip and slides
	skidding = false;
	if (impulse.Length() > max_lateral_impulse)
	{
		impulse *= max_lateral_impulse / impulse.Length();
		skidding = true;
	}

	b->ApplyLinearImpulse(impulse, b->GetWorldCenter(), true);

	// Wheels do not spin around themselves on the floor
	b->ApplyAngularImpulse(0.1f * b->GetInertia() * -b->GetAngularVelocity(), true);
}

// Image of a texture centered on a body, rotated with it. Height in pixels, width keeps the proportions of the image
static void DrawBodyTexture(const b2Body* body, const Texture2D& texture, float height)
{
	float width = height * (float)texture.width / (float)texture.height;
	Vector2 p = LocalToWorld(body, 0.0f, 0.0f);

	Rectangle source = { 0.0f, 0.0f, (float)texture.width, (float)texture.height };
	Rectangle dest = { p.x, p.y, width, height };
	Vector2 origin = { width / 2.0f, height / 2.0f };
	DrawTexturePro(texture, source, dest, origin, body->GetAngle() * RAD2DEG, WHITE);
}

void Tire::Draw(const Texture2D* texture) const
{
	if (texture != NULL && texture->id != 0)
	{
		DrawBodyTexture(body->body, *texture, Car::tire_half_height * 2.0f);
		return;
	}

	Color color = skidding ? Color{ 90, 90, 90, 255 } : Color{ 25, 25, 25, 255 };
	DrawBodyRectangle(body->body, 0.0f, 0.0f, Car::tire_half_width * 2.0f, Car::tire_half_height * 2.0f, color);
}

// CarSkin -------------------------------------------------------------------

static Texture2D LoadSkinTexture(const char* path)
{
	Texture2D texture = LoadTexture(path);
	if (texture.id != 0)
	{
		// The images are big and drawn small: mipmaps keep them smooth
		GenTextureMipmaps(&texture);
		SetTextureFilter(texture, TEXTURE_FILTER_TRILINEAR);
	}
	return texture;
}

bool CarSkin::Load(const char* body_path, const char* front_left, const char* front_right, const char* rear_left, const char* rear_right)
{
	body = LoadSkinTexture(body_path);
	tires[Car::FRONT_LEFT] = LoadSkinTexture(front_left);
	tires[Car::FRONT_RIGHT] = LoadSkinTexture(front_right);
	tires[Car::REAR_LEFT] = LoadSkinTexture(rear_left);
	tires[Car::REAR_RIGHT] = LoadSkinTexture(rear_right);

	bool ok = body.id != 0;
	for (int i = 0; i < Car::TIRE_COUNT; ++i)
		ok = ok && tires[i].id != 0;
	return ok;
}

void CarSkin::Unload()
{
	if (body.id != 0)
		UnloadTexture(body);
	body = Texture2D{ 0 };

	for (int i = 0; i < Car::TIRE_COUNT; ++i)
	{
		if (tires[i].id != 0)
			UnloadTexture(tires[i]);
		tires[i] = Texture2D{ 0 };
	}
}

// Car ---------------------------------------------------------------------

Car::Car(ModulePhysics* physics, int x, int y, const CarSkin* skin)
	: chassis(NULL)
	, skin(skin)
	, front_left_joint(NULL)
	, front_right_joint(NULL)
	, steer_angle(0.0f)
	, braking(false)
	, drifting(false)
	, drift_ready(false)
	, nitro(nitro_capacity)
	, nitro_active(false)
	, touching_wall(false)
	, previous_velocity(0.0f, 0.0f)
	, wall_impact_speed(0.0f)
{
	chassis = physics->CreateRectangle(x, y, chassis_half_width, chassis_half_height, chassis_density);

	for (int j = 0; j < 2; ++j)
	{
		last_rear_position[j] = Vector2{ 0.0f, 0.0f };
		rear_was_sliding[j] = false;
	}

	// Local position of every wheel, same order as TireId
	const int offsets[TIRE_COUNT][2] = {
		{ -tire_offset_x, -tire_offset_y }, // FRONT_LEFT
		{ tire_offset_x, -tire_offset_y },  // FRONT_RIGHT
		{ -tire_offset_x, tire_offset_y },  // REAR_LEFT
		{ tire_offset_x, tire_offset_y }    // REAR_RIGHT
	};

	for (int i = 0; i < TIRE_COUNT; ++i)
	{
		tires[i].Create(physics, x + offsets[i][0], y + offsets[i][1]);

		// Every joint starts locked at 0: the rear ones stay like this forever
		b2RevoluteJoint* joint = physics->CreateRevoluteJoint(chassis, tires[i].body, offsets[i][0], offsets[i][1], 0.0f, 0.0f);

		if (i == FRONT_LEFT)
			front_left_joint = joint;
		else if (i == FRONT_RIGHT)
			front_right_joint = joint;
	}
}

void Car::Update()
{
	b2Body* body = chassis->body;
	float mass = GetTotalMass();

	// Crash against a wall: lose speed --------------------------------------
	b2Vec2 wall_normal;
	bool touching = IsTouchingWall(wall_normal);
	if (touching && !touching_wall)
	{
		// Impact strength = speed towards the wall BEFORE the crash. The physics step already
		// slowed the car down, so we use the velocity of the previous frame. wall_normal: wall -> car
		float impact = -b2Dot(previous_velocity, wall_normal);
		if (impact > wall_impact_speed)
			wall_impact_speed = impact;
		
		// Direction along the wall, the side the car is looking to
		b2Vec2 forward = body->GetWorldVector(b2Vec2(0.0f, -1.0f));
		b2Vec2 tangent(-wall_normal.y, wall_normal.x);
		if (b2Dot(tangent, forward) < 0.0f)
			tangent = -tangent;

		// Less speed (wall_speed_factor), only along the wall, and a small push out
		float speed_along = wall_speed_factor * b2Dot(body->GetLinearVelocity(), tangent);
		if (speed_along < 0.0f)
			speed_along = 0.0f;
		b2Vec2 v = speed_along * tangent + wall_bounce_speed * wall_normal;

		body->SetLinearVelocity(v);
		body->SetAngularVelocity(0.0f);
		for (int i = 0; i < TIRE_COUNT; ++i)
			tires[i].body->body->SetLinearVelocity(v);
	}
	touching_wall = touching;
	previous_velocity = body->GetLinearVelocity();

	float speed = GetSpeed();

	// Steering ---------------------------------------------------------------
	float steer_input = 0.0f;
	if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT))
		steer_input -= 1.0f;
	if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT))
		steer_input += 1.0f;

	// Fast car: smaller steering angle, if not it would spin
	float speed_factor = fabsf(speed) / top_speed;
	if (speed_factor > 1.0f)
		speed_factor = 1.0f;
	float steer_lock = max_steer_angle * (1.0f - (1.0f - min_steer_factor) * speed_factor);

	// Turn the wheels little by little towards the target angle
	// Drift: SPACE held while the car moves
	if (!IsKeyDown(KEY_SPACE))
		drift_ready = true;
	drifting = drift_ready && IsKeyDown(KEY_SPACE) && speed > 1.0f;
	if (drifting)
		steer_lock *= drift_steer_factor;

	float target_angle = steer_input * steer_lock;
	float max_step = steer_speed * PHYSICS_DT;
	float diff = target_angle - steer_angle;
	if (diff > max_step)
		diff = max_step;
	else if (diff < -max_step)
		diff = -max_step;
	steer_angle += diff;

	// Lower limit == upper limit: the joint holds the wheel at exactly that angle
	float angle = steer_angle * DEGTORAD;
	front_left_joint->SetLimits(angle, angle);
	front_right_joint->SetLimits(angle, angle);

	// Grip of the wheels ------------------------------------------------------
	// Each wheel holds a quarter of the car: max sideways force = (m / 4) * grip
	// Impulse per step = force * dt
	float quarter_mass = mass / (float)TIRE_COUNT;
	for (int i = 0; i < TIRE_COUNT; ++i)
	{
		float grip = (i == FRONT_LEFT || i == FRONT_RIGHT) ? front_grip : rear_grip;
		if (drifting && (i == REAR_LEFT || i == REAR_RIGHT))
			grip *= drift_rear_grip_factor;
		tires[i].UpdateFriction(quarter_mass * grip * PHYSICS_DT);
	}

	// Engine and brake ----------------------------------------------------------
	braking = IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN);

	b2Vec2 forward = body->GetWorldVector(b2Vec2(0.0f, -1.0f));

	// Nitro: W (or UP) while there is nitro left. It burns little by little
	nitro_active = (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) && nitro > 0.0f && !braking;
	if (nitro_active)
	{
		nitro -= nitro_consumption * PHYSICS_DT;
		if (nitro < 0.0f)
			nitro = 0.0f;

		// Extra push on the rear wheels, up to top_speed * nitro_top_speed_factor
		if (speed < top_speed * nitro_top_speed_factor)
		{
			float force = mass * nitro_acceleration / 2.0f;
			for (int i = REAR_LEFT; i <= REAR_RIGHT; ++i)
			{
				b2Body* tire = tires[i].body->body;
				tire->ApplyForce(force * tires[i].GetForwardNormal(), tire->GetWorldCenter(), true);
			}
		}
	}
	else if (speed > top_speed)
	{
		// Faster than top_speed (after the nitro): slow down little by little until top_speed
		float force = mass * over_speed_deceleration;
		float force_to_top = mass * (speed - top_speed) / PHYSICS_DT;
		if (force > force_to_top)
			force = force_to_top;
		body->ApplyForceToCenter(-force * forward, true);
	}

	// Drifting costs speed
	if (drifting && speed > 0.0f)
	{
		float force = mass * drift_deceleration;
		float force_to_stop = mass * speed / PHYSICS_DT;
		if (force > force_to_stop)
			force = force_to_stop;
		body->ApplyForceToCenter(-force * forward, true);
	}

	if (braking)
	{
		// Brake against the motion, little by little, down to brake_min_speed
		float speed_to_lose = speed - brake_min_speed;
		if (speed_to_lose > 0.0f)
		{
			float force = mass * brake_deceleration;
			float force_to_min = mass * speed_to_lose / PHYSICS_DT; // never below brake_min_speed
			if (force > force_to_min)
				force = force_to_min;

			body->ApplyForceToCenter(-force * forward, true);
		}
	}
	else
	{
		// The engine always pushes: lots of acceleration at low speed, none at top_speed
		float acceleration = engine_acceleration * (1.0f - speed / top_speed);
		if (acceleration > 0.0f)
		{
			// Rear wheel drive: half of the force on each rear wheel
			float force = mass * acceleration / 2.0f;
			for (int i = REAR_LEFT; i <= REAR_RIGHT; ++i)
			{
				b2Body* tire = tires[i].body->body;
				tire->ApplyForce(force * tires[i].GetForwardNormal(), tire->GetWorldCenter(), true);
			}
		}
	}

	UpdateSkidMarks();
}

void Car::AddNitro(float amount)
{
	nitro += amount;
	if (nitro > nitro_capacity)
		nitro = nitro_capacity;
}

void Car::UpdateSkidMarks()
{
	for (int j = 0; j < 2; ++j)
	{
		const Tire& tire = tires[REAR_LEFT + j];
		b2Vec2 p = tire.body->body->GetPosition();
		Vector2 position = { p.x * PIXELS_PER_METER, p.y * PIXELS_PER_METER };

		// The wheel leaves a mark while it slides sideways fast enough
		bool sliding = tire.GetLateralVelocity().Length() > skid_min_slide;
		if (sliding && rear_was_sliding[j])
			skid_marks.push_back(SkidMark{ last_rear_position[j], position });

		last_rear_position[j] = position;
		rear_was_sliding[j] = sliding;
	}

	while ((int)skid_marks.size() > max_skid_marks)
		skid_marks.pop_front();
}

void Car::Draw() const
{
	// Skid marks first: under the car
	for (const SkidMark& mark : skid_marks)
		DrawLineEx(mark.from, mark.to, tire_half_width * 2.0f, Color{ 20, 20, 20, 140 });

	// Length of the drawn body: with the skin, the image is scaled so its axles fall on the wheels
	bool has_skin = skin != NULL && skin->body.id != 0;
	float body_length = has_skin ? (tire_offset_y * 2.0f) / body_sprite_wheelbase : chassis_half_height * 2.0f;

	// Nitro flame behind the car: random length every frame, so it flickers
	if (nitro_active)
	{
		float back = body_length / 2.0f;
		float length = (float)GetRandomValue(18, 34);
		DrawBodyRectangle(chassis->body, 0.0f, back + length / 2.0f, 16.0f, length, Color{ 255, 120, 0, 220 });
		DrawBodyRectangle(chassis->body, 0.0f, back + length / 4.0f, 8.0f, length / 2.0f, Color{ 255, 240, 120, 255 });
	}

	// Wheels under the body: the suspension arms of the image go over them
	for (int i = 0; i < TIRE_COUNT; ++i)
		tires[i].Draw(skin != NULL ? &skin->tires[i] : NULL);

	if (has_skin)
		DrawBodyTexture(chassis->body, skin->body, body_length);
	else
		DrawBodyRectangle(chassis->body, 0.0f, 0.0f, chassis_half_width * 2.0f, chassis_half_height * 2.0f, Color{ 200, 30, 30, 255 });
}

// Image centered at a point, rotated (radians). Height in pixels, width keeps the proportions of the image
static void DrawTextureAt(const Texture2D& texture, float x, float y, float height, float angle, Color tint)
{
	float width = height * (float)texture.width / (float)texture.height;
	Rectangle source = { 0.0f, 0.0f, (float)texture.width, (float)texture.height };
	Rectangle dest = { x, y, width, height };
	Vector2 origin = { width / 2.0f, height / 2.0f };
	DrawTexturePro(texture, source, dest, origin, angle * RAD2DEG, tint);
}

void Car::DrawGhost(const CarSkin* skin, const CarSample& sample, float alpha)
{
	bool has_skin = skin != NULL && skin->body.id != 0;
	float body_length = has_skin ? (tire_offset_y * 2.0f) / body_sprite_wheelbase : chassis_half_height * 2.0f;
	Color tint = Fade(WHITE, alpha);

	float cos_a = cosf(sample.angle);
	float sin_a = sinf(sample.angle);

	// Same positions as the wheels of the real car
	const float offsets[TIRE_COUNT][2] = {
		{ -(float)tire_offset_x, -(float)tire_offset_y }, // FRONT_LEFT
		{ (float)tire_offset_x, -(float)tire_offset_y },  // FRONT_RIGHT
		{ -(float)tire_offset_x, (float)tire_offset_y },  // REAR_LEFT
		{ (float)tire_offset_x, (float)tire_offset_y }    // REAR_RIGHT
	};

	// Wheels under the body
	for (int i = 0; i < TIRE_COUNT; ++i)
	{
		float x = sample.x + offsets[i][0] * cos_a - offsets[i][1] * sin_a;
		float y = sample.y + offsets[i][0] * sin_a + offsets[i][1] * cos_a;

		// Only the front wheels turn
		bool front = (i == FRONT_LEFT || i == FRONT_RIGHT);
		float angle = sample.angle + (front ? sample.steer * DEG2RAD : 0.0f);

		if (has_skin && skin->tires[i].id != 0)
		{
			DrawTextureAt(skin->tires[i], x, y, tire_half_height * 2.0f, angle, tint);
		}
		else
		{
			Rectangle rec = { x, y, tire_half_width * 2.0f, tire_half_height * 2.0f };
			Vector2 origin = { (float)tire_half_width, (float)tire_half_height };
			DrawRectanglePro(rec, origin, angle * RAD2DEG, Fade(Color{ 25, 25, 25, 255 }, alpha));
		}
	}

	if (has_skin)
	{
		DrawTextureAt(skin->body, sample.x, sample.y, body_length, sample.angle, tint);
	}
	else
	{
		Rectangle rec = { sample.x, sample.y, chassis_half_width * 2.0f, chassis_half_height * 2.0f };
		Vector2 origin = { (float)chassis_half_width, (float)chassis_half_height };
		DrawRectanglePro(rec, origin, sample.angle * RAD2DEG, Fade(Color{ 200, 30, 30, 255 }, alpha));
	}
}

void Car::Destroy(ModulePhysics* physics)
{
	// Destroying a body also destroys its joints
	for (int i = 0; i < TIRE_COUNT; ++i)
	{
		physics->DestroyBody(tires[i].body);
		tires[i].body = NULL;
	}

	physics->DestroyBody(chassis);
	chassis = NULL;
	front_left_joint = NULL;
	front_right_joint = NULL;
}

bool Car::Owns(const PhysBody* body) const
{
	if (body == NULL)
		return false;

	if (body == chassis)
		return true;

	for (int i = 0; i < TIRE_COUNT; ++i)
	{
		if (body == tires[i].body)
			return true;
	}
	return false;
}

bool Car::TakeWallImpact(float& impact_speed)
{
	impact_speed = wall_impact_speed;
	bool crashed = wall_impact_speed > 0.0f;
	wall_impact_speed = 0.0f;
	return crashed;
}

bool Car::IsTouchingWall(b2Vec2& normal) const
{
	b2Body* parts[TIRE_COUNT + 1] = { chassis->body };
	for (int i = 0; i < TIRE_COUNT; ++i)
		parts[i + 1] = tires[i].body->body;

	normal.SetZero();
	bool touching = false;

	for (b2Body* part : parts)
	{
		for (b2ContactEdge* edge = part->GetContactList(); edge != NULL; edge = edge->next)
		{
			b2Contact* contact = edge->contact;
			if (!contact->IsTouching() || edge->other->GetType() != b2_staticBody)
				continue;

			// Box2D normal goes from fixture A to fixture B: we want it from the wall to the car
			b2WorldManifold manifold;
			contact->GetWorldManifold(&manifold);
			b2Vec2 n = manifold.normal;
			if (contact->GetFixtureA()->GetBody() == part)
				n = -n;

			normal += n;
			touching = true;
		}
	}

	if (touching)
		normal.Normalize();

	return touching;
}

void Car::GetPosition(float& x, float& y) const
{
	b2Vec2 pos = chassis->body->GetPosition();
	x = pos.x * PIXELS_PER_METER;
	y = pos.y * PIXELS_PER_METER;
}

// Speed along the direction the car looks. Negative: going backwards
float Car::GetSpeed() const
{
	b2Body* body = chassis->body;
	b2Vec2 forward = body->GetWorldVector(b2Vec2(0.0f, -1.0f));
	return b2Dot(forward, body->GetLinearVelocity());
}

float Car::GetTotalMass() const
{
	float mass = chassis->body->GetMass();
	for (int i = 0; i < TIRE_COUNT; ++i)
		mass += tires[i].body->body->GetMass();
	return mass;
}
