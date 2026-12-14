#include "Globals.h"
#include "Application.h"
#include "ModuleRender.h"
#include "ModuleGame.h"
#include "ModulePhysics.h"
#include "ModuleAudio.h"
#include "Car.h"

#include <math.h>
#include <algorithm>
#include <string>
#include <fstream>

// Space between the finish line and the front of the car (pixels)
#define START_GAP 20

// Countdown before the race (seconds): 3, 2, 1, GO
#define BEEP_2_TIME 1.06f
#define BEEP_1_TIME 2.00f
#define COUNTDOWN_TIME 2.94f
#define GO_TEXT_TIME 1.10f

// Camera zoom: 1.0 = normal, bigger = closer (everything looks bigger), smaller = see more of the map
#define CAMERA_ZOOM 0.65f
// Minimum distance driven in the lap before coming back to "Inicio" counts as a lap (pixels)在返回“起点”（Inicio）之前，单圈内行驶的最小距离
#define MIN_LAP_DISTANCE 3000.0f

// 名字最大长度
// Maximum number of letters of the name
#define MAX_NAME_LENGTH 12

// 最佳成绩存档（第 1 行名字，第 2 行时间）
// File with the best record (line 1: name, line 2: time)
#define BEST_RECORD_FILE "highscore.txt"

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

	// Lap timer单圈计时器
	start_time = 0.0f;
	lap_time = 0.0f;
	distance_travelled = 0.0f;
	last_car_position = Vector2{ 0.0f, 0.0f };
	has_last_position = false;

	// Finish line终点线
	finish_line = Rectangle{ 0.0f, 0.0f, 0.0f, 0.0f };
	has_finish_line = false;
	finish_line_horizontal = true;

	// Buttons of the results screen (placed every frame by LayoutResultButtons)结果界面上的按钮
	restart_button = Rectangle{ 0.0f, 0.0f, 0.0f, 0.0f };
	quit_button = Rectangle{ 0.0f, 0.0f, 0.0f, 0.0f };

	// 名字和最佳成绩
	// Name and best record
	player_name = "";
	name_submitted = false;
	record_beaten = false;
	best_name = "";
	best_time = 0.0f;
	has_best = false;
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
	// 读取上一次的最佳成绩
	// Load the best record of the previous games
	LoadBestRecord();

	//终点线
	// Finish line
	has_finish_line = map.GetLayerBounds("Meta", finish_line);
	if (!has_finish_line)
	{
		// Fallback: the "Inicio" layer of the map
		has_finish_line = map.GetLayerBounds("Inicio", finish_line);
	}

	if (has_finish_line)
	{
		finish_line_horizontal = (finish_line.width >= finish_line.height);
		LOG("Finish line: (%.0f, %.0f) %.0f x %.0f px, %s",
			finish_line.x, finish_line.y, finish_line.width, finish_line.height,
			finish_line_horizontal ? "horizontal" : "vertical");
	}
	else
	{
		LOG("No Meta or Inicio layer: a lap can not be detected");
	}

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
	// 单圈计时器及单圈检测重置为零
	// Lap timer and lap detection back to zero
	start_time = 0.0f;
	lap_time = 0.0f;
	distance_travelled = 0.0f;
	has_last_position = false;

	// 新的一圈：名字可以重新输入
	// New lap: the name can be typed / saved again
	name_submitted = false;
	record_beaten = false;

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
	// R: back to the start (not on the results screen: there "R" is a letter of the name)
	if (IsKeyPressed(KEY_R) && race_state != RaceState::FINISHED)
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
			// would count from the moment the program was launched)
			start_time = (float)GetTime();
			distance_travelled = 0.0f;
			has_last_position = false;
		}
		break;

	case RaceState::RACING:
		car->Update();
		if (go_timer > 0.0f)
			go_timer -= dt;
		//是否完成了一圈
		// One lap done? (leaves "Inicio" and comes back)
		CheckLapFinish();
		break;
	case RaceState::FINISHED:
		// Results screen: type the name, save the time, then RESTART / QUIT
		LayoutResultButtons();

		if (!name_submitted)
		{
			// 键盘输入的字母
			// Letters typed with the keyboard
			int pressed = 0;
			while ((pressed = GetCharPressed()) > 0)
			{
				if (pressed >= 32 && pressed <= 126 && (int)player_name.size() < MAX_NAME_LENGTH)
					player_name += (char)pressed;
			}

			// 退格删除
			// BACKSPACE deletes the last letter
			if (IsKeyPressed(KEY_BACKSPACE) && !player_name.empty())
				player_name.pop_back();

			// 回车保存并与上一次的成绩比较
			// ENTER saves the time and compares it with the previous record
			if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER))
				SubmitRecord();

			if (IsKeyPressed(KEY_ESCAPE))
				App->quit = true;
		}
		else
		{
			if (IsKeyPressed(KEY_R))
				ResetCar();

			if (IsKeyPressed(KEY_ESCAPE))
				App->quit = true;

			if (CheckCollisionPointRec(GetMousePosition(), restart_button) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
				ResetCar();

			if (CheckCollisionPointRec(GetMousePosition(), quit_button) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
				App->quit = true;
		}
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
Vector2 ModuleGame::CarPosition() const
{
	float x, y;
	car->GetPosition(x, y);
	return Vector2{ x, y };
}
// 一圈 = 赛车真正穿过终点线（Meta 那条格子线），而且要跑够整整一圈的距离
// One lap = the car crosses the finish line (the "Meta" strip) after a whole lap
void ModuleGame::CheckLapFinish()
{
	Vector2 pos = CarPosition();
	// 计算行驶距离
	// Distance driven: avoids a "lap" by moving back and forth next to the start
	// 上一帧的位置：穿越动作发生在两个位置之间
	if (has_last_position)
	{
		float dx = pos.x - last_car_position.x;
		float dy = pos.y - last_car_position.y;
		distance_travelled += sqrtf(dx * dx + dy * dy);
	}
	// 各位置到终点线轴线的距离（负值表示在一侧，正值表示在另一侧）
	// Position in the previous frame: the crossing happens between the two
	Vector2 previous = last_car_position;
	bool had_previous = has_last_position;

	last_car_position = pos;
	has_last_position = true;

	if (!has_finish_line || !had_previous)
		return;
	// 车辆必须是“穿过”终点线，而不是从旁边经过
	// Distance of each position to the axis of the line (negative = one side, positive = the other)
	float side_before;
	float side_now;

	if (finish_line_horizontal)
	{
		float line_y = finish_line.y + finish_line.height / 2.0f;
		// 穿越判定：之前在轴线的一侧，现在到了另一侧
		// The car has to cross over the line, not next to it
		if (previous.x < finish_line.x || previous.x > finish_line.x + finish_line.width ||
			pos.x < finish_line.x || pos.x > finish_line.x + finish_line.width)
			return;

		side_before = previous.y - line_y;
		side_now = pos.y - line_y;
	}
	else
	{
		float line_x = finish_line.x + finish_line.width / 2.0f;

		if (previous.y < finish_line.y || previous.y > finish_line.y + finish_line.height ||
			pos.y < finish_line.y || pos.y > finish_line.y + finish_line.height)
			return;

		side_before = previous.x - line_x;
		side_now = pos.x - line_x;
	}

	// Crossing: before the line on one side, now on the other one
	bool crossed = ((side_before < 0.0f) != (side_now < 0.0f));
	if (!crossed)
		return;
	// 刚过“出​​发”（GO）标志后的那次经过不计入：因为车辆是在起跑线后方启动的
	// The crossing just after the GO does not count: the car starts behind the line
	if (distance_travelled > MIN_LAP_DISTANCE)
	{
		lap_time = (float)GetTime() - start_time;
		race_state = RaceState::FINISHED;
		LOG("Lap finished: %.3f s", lap_time);
		// 停止车辆：在同一位置重新创建车辆时，其初始速度为零，
		// 这样它就不会在显示结算界面时继续加速或滑行
		// Stop the car: the same car created again in the same place starts with zero
		// speed, so it does not keep accelerating / coasting behind the results screen
		float x, y;
		car->GetPosition(x, y);
		car->Destroy(App->physics);
		delete car;
		car = new Car(App->physics, (int)x, (int)y, &player_skin);
	}
}
// 格式化为“分:秒.毫秒”
// "minutes:seconds.milliseconds" (example: 1:07.482)
const char* ModuleGame::FormatLapTime(float seconds)
{
	if (seconds < 0.0f)
		seconds = 0.0f;

	int total_ms = (int)(seconds * 1000.0f + 0.5f);
	int minutes = total_ms / 60000;
	int secs = (total_ms / 1000) % 60;
	int ms = total_ms % 1000;

	return TextFormat("%d:%02d.%03d", minutes, secs, ms);
}
// 两个按钮的布局：居中排列，左右各一个
// Place of the two buttons: in the middle, one on the left and one on the right
void ModuleGame::LayoutResultButtons()
{
	const float button_width = 260.0f;
	const float button_height = 70.0f;
	const float gap = 40.0f;
	const float y = SCREEN_HEIGHT - 160.0f;

	restart_button = Rectangle{ SCREEN_WIDTH / 2.0f - button_width - gap / 2.0f, y, button_width, button_height };
	quit_button = Rectangle{ SCREEN_WIDTH / 2.0f + gap / 2.0f, y, button_width, button_height };
}
// 简单的按钮：鼠标悬停时显示为黄色
// Simple button: yellow when the mouse is on it
static void DrawButton(Rectangle rect, const char* label)
{
	bool hovered = CheckCollisionPointRec(GetMousePosition(), rect);

	DrawRectangleRec(rect, hovered ? YELLOW : Color{ 40, 40, 40, 230 });
	DrawRectangleLinesEx(rect, 3.0f, hovered ? RAYWHITE : YELLOW);

	int font_size = 32;
	int width = MeasureText(label, font_size);
	DrawText(label, (int)(rect.x + (rect.width - width) / 2.0f),
		(int)(rect.y + (rect.height - font_size) / 2.0f), font_size,
		hovered ? BLACK : RAYWHITE);
}

void ModuleGame::DrawResultsScreen()
{
	LayoutResultButtons();
	// 覆盖全屏的深色遮罩
	// Dark layer over the whole screen
	DrawRectangle(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, Color{ 0, 0, 0, 210 });

	const int center_x = SCREEN_WIDTH / 2;

	// 标题
	// Title
	const char* title = "LAP TIME";
	DrawText(title, center_x - MeasureText(title, 40) / 2, 90, 40, RAYWHITE);

	// 单圈用时
	// The time of the lap, very big
	const char* time = FormatLapTime(lap_time);
	DrawText(time, center_x - MeasureText(time, 150) / 2, 130, 150, YELLOW);

	if (!name_submitted)
	{
		// 时间下方：名字输入框
		// Under the time: the name box
		const char* label = "YOUR NAME";
		DrawText(label, center_x - MeasureText(label, 26) / 2, 306, 26, RAYWHITE);

		Rectangle box = { (float)center_x - 210.0f, 340.0f, 420.0f, 64.0f };
		DrawRectangleRec(box, Color{ 20, 20, 20, 230 });
		DrawRectangleLinesEx(box, 3.0f, YELLOW);

		const int font_size = 36;
		bool empty = player_name.empty();
		const char* shown = empty ? "TYPE YOUR NAME" : player_name.c_str();
		DrawText(shown, (int)box.x + 16, (int)(box.y + (box.height - font_size) / 2.0f), font_size,
			empty ? DARKGRAY : RAYWHITE);

		// 闪烁的光标
		// Blinking cursor
		if (((int)(GetTime() * 2.0)) % 2 == 0)
		{
			int cursor_x = (int)box.x + 16 + (empty ? 0 : MeasureText(player_name.c_str(), font_size));
			DrawRectangle(cursor_x, (int)box.y + 14, 3, font_size + 6, YELLOW);
		}

		const char* hint = "ENTER: save your time        ESC: quit";
		DrawText(hint, center_x - MeasureText(hint, 20) / 2, 424, 20, LIGHTGRAY);
	}
	else
	{
		// 有没有超过上一位玩家
		// Beat the previous player or not
		const char* message = record_beaten
			? "YOU BEAT THE PREVIOUS PLAYER!"
			: "SORRY, YOU DID NOT BEAT THE PREVIOUS PLAYER";
		DrawText(message, center_x - MeasureText(message, 30) / 2, 316, 30,
			record_beaten ? GREEN : ORANGE);

		if (has_best)
		{
			const char* best = TextFormat("BEST: %s    %s", best_name.c_str(), FormatLapTime(best_time));
			DrawText(best, center_x - MeasureText(best, 26) / 2, 368, 26, RAYWHITE);
		}

		// Buttons
		DrawButton(restart_button, "RESTART");
		DrawButton(quit_button, "QUIT");

		const char* hint = "R: restart     ESC: quit";
		DrawText(hint, center_x - MeasureText(hint, 20) / 2, (int)restart_button.y + 86, 20, LIGHTGRAY);
	}
}

// 读取最佳成绩存档
// Load the best record from the file
void ModuleGame::LoadBestRecord()
{
	std::ifstream file(BEST_RECORD_FILE);
	if (!file.is_open())
	{
		has_best = false;
		return;
	}

	std::string name;
	float time = 0.0f;
	if (std::getline(file, name) && (file >> time))
	{
		best_name = name;
		best_time = time;
		has_best = true;
		LOG("Best record loaded: %s %.3f s", best_name.c_str(), best_time);
	}
	else
	{
		has_best = false;
	}

	file.close();
}

// 把最佳成绩写进文件
// Write the best record in the file
bool ModuleGame::SaveBestRecord() const
{
	std::ofstream file(BEST_RECORD_FILE);
	if (!file.is_open())
	{
		LOG("Could not save the record in %s", BEST_RECORD_FILE);
		return false;
	}

	file << best_name << "\n" << best_time << "\n";
	file.close();

	LOG("Best record saved: %s %.3f s", best_name.c_str(), best_time);
	return true;
}

// 结算页按回车：和上一次的成绩比较，只有更快才覆盖
// ENTER on the results screen: only a faster time overwrites the saved record
void ModuleGame::SubmitRecord()
{
	if (player_name.empty())
		player_name = "PLAYER";

	if (!has_best || lap_time < best_time)
	{
		// 超过上一位玩家（或者还没有记录）
		// Better than the previous player (or there is no record yet)
		best_name = player_name;
		best_time = lap_time;
		has_best = true;
		record_beaten = true;
		SaveBestRecord();
	}
	else
	{
		// 没有超过：文件保持原样
		// Not better: the file is not touched
		record_beaten = false;
	}

	name_submitted = true;
	LOG("Record submitted: %s %.3f s (beaten: %d)", player_name.c_str(), lap_time, (int)record_beaten);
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

void ModuleGame::DrawHud()
{
	float km_h = car->GetSpeed() * 3.6f;

	DrawText(TextFormat("%3d km/h", (int)roundf(km_h)), 20, SCREEN_HEIGHT - 60, 40, RAYWHITE);
	DrawText(TextFormat("Steer: %+.0f deg", car->steer_angle), 220, SCREEN_HEIGHT - 50, 20, RAYWHITE);

	if (car->IsBraking())
		DrawText("BRAKE", 420, SCREEN_HEIGHT - 50, 20, RED);

	if (car->IsDrifting())
		DrawText("DRIFT", 500, SCREEN_HEIGHT - 50, 20, ORANGE);
	// Lap timer (top of the screen): counts while racing, frozen on the results screen
	const char* time_text;
	if (race_state == RaceState::RACING)
		time_text = TextFormat("TIME %s", FormatLapTime((float)GetTime() - start_time));
	else if (race_state == RaceState::FINISHED)
		time_text = TextFormat("TIME %s", FormatLapTime(lap_time));
	else
		time_text = "TIME 0:00.000";

	DrawText(time_text, (SCREEN_WIDTH - MeasureText(time_text, 40)) / 2, 20, 40, RAYWHITE);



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
	// Results screen
	if (race_state == RaceState::FINISHED)
		DrawResultsScreen();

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
