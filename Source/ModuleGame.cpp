#include "Globals.h"
#include "Application.h"
#include "ModuleRender.h"
#include "ModuleGame.h"
#include "ModulePhysics.h"
#include "ModuleAudio.h"
#include "Car.h"

#include <math.h>
#include <algorithm>

// Space between the finish line and the front of the car (pixels)
#define START_GAP 20

// Countdown before the race (seconds): 3, 2, 1, GO
#define BEEP_2_TIME 1.06f
#define BEEP_1_TIME 2.00f
#define COUNTDOWN_TIME 2.94f
#define GO_TEXT_TIME 1.10f

// Camera zoom: 1.0 = normal, bigger = closer (everything looks bigger), smaller = see more of the map
#define CAMERA_ZOOM 0.65f

// Walls ----------------------------------------------------------------------
// Radius of the curves at the corners of the walls (pixels). Bigger: rounder corners
#define WALL_CORNER_RADIUS 128.0f
// Holes in the walls of the map smaller than this are closed (pixels)
#define WALL_JOIN_DISTANCE 80.0f
// Collision lines of the walls (the real look will come from the map)
#define WALL_LINE_THICKNESS 3.0f
#define WALL_LINE_COLOR YELLOW

ModuleGame::ModuleGame(Application* app, bool start_enabled) : Module(app, start_enabled)
{
	walls = NULL;
	car = NULL;
	show_help = false;
	race_state = RaceState::WAITING;
	countdown = 0.0f;
	go_timer = 0.0f;
	countdown_fx = 0;
}

ModuleGame::~ModuleGame()
{}

// Load assets
bool ModuleGame::Start()
{
	LOG("Loading game scene");

	App->renderer->SetBackgroundColor(BLACK);
	App->renderer->camera_2d.zoom = CAMERA_ZOOM;

	if (!map.Load("Assets/Mapa_Tiled/racing_circuit_F1_Shanghai.tmx"))
		return false;

	// Walls: the tiles of "Muros" are only a guide. We follow them and build smooth lines:
	// diagonal steps become straight lines and the corners become curves
	wall_lines = map.GetLayerLines("Muros", WALL_CORNER_RADIUS, WALL_JOIN_DISTANCE);
	walls = App->physics->CreateStaticLines(wall_lines);
	LOG("Walls: %d lines", (int)wall_lines.size());

	if (!player_skin.Load("Assets/Texture/car_body.png",
		"Assets/Texture/tire_left.png", "Assets/Texture/tire_right.png",
		"Assets/Texture/tire_left.png", "Assets/Texture/tire_right.png"))
		LOG("Could not load the car skin: the car is drawn with rectangles");

	countdown_fx = App->audio->LoadFx("Assets/Audio/Fx/231count.wav");
	
	FindStartPositions();
	ResetCar();

	return true;
}

// Unload assets
bool ModuleGame::CleanUp()
{
	LOG("Unloading game scene");

	if (car != NULL)
	{
		car->Destroy(App->physics);
		delete car;
		car = NULL;
	}

	App->physics->DestroyBody(walls);
	walls = NULL;

	map.Unload();
	wall_lines.clear();
	player_skin.Unload();

	return true;
}

void ModuleGame::FindStartPositions()
{
	start_positions = map.GetLayerTileCenters("Inicio");

	Rectangle meta;
	bool has_meta = map.GetLayerBounds("Meta", meta);

	if (start_positions.empty())
	{
		// No "Inicio" layer: centered just below the finish line, or the center of the map
		LOG("No Inicio layer: using the Meta layer to place the car");
		if (has_meta)
			start_positions.push_back(Vector2{ meta.x + meta.width / 2.0f, meta.y + meta.height + START_GAP + Car::chassis_half_height });
		else
			start_positions.push_back(Vector2{ map.GetWidthInPixels() / 2.0f, map.GetHeightInPixels() / 2.0f });
		return;
	}

	if (has_meta)
	{
		// Sort by distance to the center of the finish line: the first one is the pole position
		Vector2 meta_center = { meta.x + meta.width / 2.0f, meta.y + meta.height / 2.0f };
		auto distance = [&](const Vector2& p)
		{
			float dx = p.x - meta_center.x;
			float dy = p.y - meta_center.y;
			return dx * dx + dy * dy;
		};
		std::sort(start_positions.begin(), start_positions.end(),
			[&](const Vector2& a, const Vector2& b) { return distance(a) < distance(b); });
	}

	LOG("Start grid: %d positions", (int)start_positions.size());
}

void ModuleGame::ResetCar()
{
	if (car != NULL)
	{
		car->Destroy(App->physics);
		delete car;
	}

	// The player starts last: the position farthest from the finish line
	const Vector2& start = start_positions.back();
	car = new Car(App->physics, (int)start.x, (int)start.y, &player_skin);
	race_state = RaceState::WAITING;
	countdown = 0.0f;
	go_timer = 0.0f;
	App->audio->StopFx(countdown_fx);
	UpdateCamera();
}

// Runs after the physics step and BEFORE the renderer starts the camera:
// the camera looks at the car where it is drawn this frame
update_status ModuleGame::PreUpdate()
{
	UpdateCamera();

	return UPDATE_CONTINUE;
}

update_status ModuleGame::Update()
{
	// R: back to the start
	if (IsKeyPressed(KEY_R))
		ResetCar();

	// P: show / hide the controls
	if (IsKeyPressed(KEY_P))
		show_help = !show_help;

	// Before the GO the car gets no forces, so it does not move
	float dt = GetFrameTime();
	switch (race_state)
	{
	case RaceState::WAITING:
		if (IsKeyPressed(KEY_SPACE))
		{
			race_state = RaceState::COUNTDOWN;
			countdown = COUNTDOWN_TIME;
			App->audio->PlayFx(countdown_fx);
		}
		break;

	case RaceState::COUNTDOWN:
		countdown -= dt;
		if (countdown <= 0.0f)
		{
			race_state = RaceState::RACING;
			go_timer = GO_TEXT_TIME;
		}
		break;

	case RaceState::RACING:
		car->Update();
		if (go_timer > 0.0f)
			go_timer -= dt;
		break;
	}

	// Draw (world pixels) ------------------------------------------------------
	const Camera2D& camera = App->renderer->camera_2d;

	map.DrawImageLayer("Map", camera, true);
	map.DrawLayer("Meta", camera);
	DrawWalls();
	car->Draw();

	return UPDATE_CONTINUE;
}

// After the physics debug draw: the HUD goes on top of everything
update_status ModuleGame::PostUpdate()
{
	// HUD in screen pixels: leave the camera and come back
	EndMode2D();
	DrawHud();
	BeginMode2D(App->renderer->camera_2d);

	return UPDATE_CONTINUE;
}

void ModuleGame::UpdateCamera()
{
	float x, y;
	car->GetPosition(x, y);
	App->renderer->camera_2d.target = Vector2{ x, y };
}

void ModuleGame::DrawGround() const
{
	const Camera2D& cam = App->renderer->camera_2d;

	// Only the part of the world we see
	Vector2 top_left = GetScreenToWorld2D(Vector2{ 0.0f, 0.0f }, cam);
	Vector2 bottom_right = GetScreenToWorld2D(Vector2{ (float)SCREEN_WIDTH, (float)SCREEN_HEIGHT }, cam);

	const float cell = 100.0f; // 5 m
	float start_line_x = floorf(top_left.x / cell) * cell;
	float start_line_y = floorf(top_left.y / cell) * cell;

	Color line = Color{ 50, 105, 50, 255 };

	for (float x = start_line_x; x <= bottom_right.x; x += cell)
		DrawLineV(Vector2{ x, top_left.y }, Vector2{ x, bottom_right.y }, line);

	for (float y = start_line_y; y <= bottom_right.y; y += cell)
		DrawLineV(Vector2{ top_left.x, y }, Vector2{ bottom_right.x, y }, line);
}

void ModuleGame::DrawWalls() const
{
	const Camera2D& cam = App->renderer->camera_2d;

	// Part of the world we see, a bit bigger
	Vector2 top_left = GetScreenToWorld2D(Vector2{ 0.0f, 0.0f }, cam);
	Vector2 bottom_right = GetScreenToWorld2D(Vector2{ (float)SCREEN_WIDTH, (float)SCREEN_HEIGHT }, cam);
	Rectangle view = { top_left.x - 50.0f, top_left.y - 50.0f, bottom_right.x - top_left.x + 100.0f, bottom_right.y - top_left.y + 100.0f };

	for (const std::vector<Vector2>& line : wall_lines)
	{
		for (int i = 0; i + 1 < (int)line.size(); ++i)
		{
			Vector2 a = line[i];
			Vector2 b = line[i + 1];

			// The box around the segment touches the view. Checking only the two ends is not enough:
			// a long straight crosses the screen with both ends outside
			Rectangle box = { MIN(a.x, b.x), MIN(a.y, b.y), fabsf(b.x - a.x) + 1.0f, fabsf(b.y - a.y) + 1.0f };
			if (CheckCollisionRecs(box, view))
				DrawLineEx(a, b, WALL_LINE_THICKNESS, WALL_LINE_COLOR);
		}
	}
}

void ModuleGame::DrawHud() const
{
	float km_h = car->GetSpeed() * 3.6f;

	DrawText(TextFormat("%3d km/h", (int)roundf(km_h)), 20, SCREEN_HEIGHT - 60, 40, RAYWHITE);
	DrawText(TextFormat("Steer: %+.0f deg", car->steer_angle), 220, SCREEN_HEIGHT - 50, 20, RAYWHITE);

	if (car->IsBraking())
		DrawText("BRAKE", 420, SCREEN_HEIGHT - 50, 20, RED);

	if (car->IsDrifting())
		DrawText("DRIFT", 500, SCREEN_HEIGHT - 50, 20, ORANGE);


	// Nitro bar
	int bar_x = 20;
	int bar_y = SCREEN_HEIGHT - 95;
	int bar_width = 200;
	int bar_height = 16;
	float fill = car->GetNitro() / Car::nitro_capacity;
	DrawText("NITRO", bar_x, bar_y - 22, 20, RAYWHITE);
	DrawRectangle(bar_x, bar_y, bar_width, bar_height, Color{ 0, 0, 0, 150 });
	DrawRectangle(bar_x, bar_y, (int)(bar_width * fill), bar_height, car->IsUsingNitro() ? ORANGE : SKYBLUE);
	DrawRectangleLines(bar_x, bar_y, bar_width, bar_height, RAYWHITE);

	// Start of the race
	if (race_state == RaceState::WAITING)
	{
		const char* text = "PRESS SPACE TO START";
		int font_size = 50;
		int y = SCREEN_HEIGHT / 2 - 150;
		DrawRectangle(0, y - 20, SCREEN_WIDTH, font_size + 40, Color{ 0, 0, 0, 150 });
		DrawText(text, (SCREEN_WIDTH - MeasureText(text, font_size)) / 2, y, font_size, YELLOW);

		const char* hint = "P: controls";
		DrawText(hint, (SCREEN_WIDTH - MeasureText(hint, 20)) / 2, y + font_size + 30, 20, RAYWHITE);
	}
	else if (race_state == RaceState::COUNTDOWN || go_timer > 0.0f)
	{
		const char* text;
		Color color;
		if (race_state == RaceState::COUNTDOWN)
		{
			float elapsed = COUNTDOWN_TIME - countdown;
			int number = (elapsed < BEEP_2_TIME) ? 3 : (elapsed < BEEP_1_TIME) ? 2 : 1;
			text = TextFormat("%d", number);
			color = (number == 3) ? RED : (number == 2) ? ORANGE : YELLOW;
		}
		else
		{
			text = "GO!";
			color = GREEN;
		}

		int font_size = 150;
		DrawText(text, (SCREEN_WIDTH - MeasureText(text, font_size)) / 2, SCREEN_HEIGHT / 2 - 200, font_size, color);
	}

	// On top of everything
	if (show_help)
		DrawHelp();
}

void ModuleGame::DrawHelp() const
{
	const char* lines[][2] = {
		{ "A / D  or  LEFT / RIGHT", "Steer" },
		{ "W  or  UP", "Nitro" },
		{ "S  or  DOWN", "Brake" },
		{ "SPACE", "Start the race / Drift" },
		{ "R", "Restart" },
		{ "P", "Show / hide this help" },
		{ "F1", "Physics debug" },
	};
	const int count = sizeof(lines) / sizeof(lines[0]);

	const int font_size = 24;
	const int line_height = 38;
	const int width = 560;
	const int height = 90 + count * line_height + 20;
	const int x = (SCREEN_WIDTH - width) / 2;
	const int y = (SCREEN_HEIGHT - height) / 2;

	DrawRectangle(x, y, width, height, Color{ 0, 0, 0, 200 });
	DrawRectangleLinesEx(Rectangle{ (float)x, (float)y, (float)width, (float)height }, 3.0f, YELLOW);

	const char* title = "CONTROLS";
	DrawText(title, x + (width - MeasureText(title, 36)) / 2, y + 25, 36, YELLOW);

	for (int i = 0; i < count; ++i)
	{
		int line_y = y + 90 + i * line_height;
		DrawText(lines[i][0], x + 30, line_y, font_size, RAYWHITE);
		DrawText(lines[i][1], x + 320, line_y, font_size, LIGHTGRAY);
	}
}

// Called from inside the physics step: only remember things, never create or destroy bodies here
// The car checks its wall contacts by itself (Car::IsTouchingWall)
void ModuleGame::OnCollision(PhysBody* bodyA, PhysBody* bodyB)
{
}
