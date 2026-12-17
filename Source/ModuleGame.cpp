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
#include <stdlib.h>

// Space between the finish line and the front of the car (pixels)
#define START_GAP 20

// Countdown before the race (seconds): 3, 2, 1, GO
#define BEEP_2_TIME 1.06f
#define BEEP_1_TIME 2.00f
#define COUNTDOWN_TIME 2.94f
#define GO_TEXT_TIME 1.10f
#define ENGINE_VOLUME_MAX 1.0f
#define ENGINE_VOLUME_CURVE 0.7f
#define ENGINE_VOLUME_SMOOTH 5.0f

#define SKID_MIN_SPEED 2.0f
#define SKID_VOLUME_MIN 0.16f
#define SKID_VOLUME_MAX 0.32f
#define SKID_ATTACK 14.0f
#define SKID_RELEASE 7.0f

// Crash against a wall
#define CRASH_MIN_IMPACT 3.0f       // m/s towards the wall: below this, no sound (rubbing)
#define CRASH_MAX_IMPACT 50.0f      // m/s towards the wall: this or more = full volume
#define CRASH_CURVE 0.6f            // < 1.0: medium crashes already sound clearly
#define CRASH_VOLUME_MIN 0.20f      // volume of the lightest crash
#define CRASH_VOLUME_MAX 1.00f      // volume of the hardest crash
#define CRASH_COOLDOWN 0.25f		// seconds without sound after a crash

// Nitro
#define NITRO_VOLUME 0.85f
#define NITRO_ATTACK_TIME 0.04f
#define NITRO_RELEASE_TIME 0.18f
#define NITRO_LOOP_FADE_TIME 0.5f

// Background music (tokyoDrift_loop.wav)
#define MUSIC_VOLUME 0.22f          // 0.0 .. 1.0: low enough to hear the engine, skid and goal well
#define MUSIC_FADE_IN_TIME 1.5f     // seconds to reach the volume after the GO
#define MUSIC_FADE_OUT_TIME 0.6f    // seconds to fade out when the lap ends

// Camera zoom: 1.0 = normal, bigger = closer (everything looks bigger), smaller = see more of the map
#define CAMERA_ZOOM 0.65f
// Minimum distance driven in the lap before coming back to "Inicio" counts as a lap (pixels)在返回“起点”（Inicio）之前，单圈内行驶的最小距离
#define MIN_LAP_DISTANCE 3000.0f

// 名字最大长度
// Maximum number of letters of the name
#define MAX_NAME_LENGTH 12

// Time trial: the ghost is the lap of the best time (binary file next to highscore.txt)
#define REPLAY_FILE "ghost.dat"
#define REPLAY_SAMPLE_INTERVAL (1.0f / 30.0f)   // seconds between two recorded moments
#define REPLAY_MAX_SAMPLES 100000
#define GHOST_ALPHA 0.45f                       // 1.0 = solid, smaller = more transparent

// 排行榜存档：每个玩家两行（第 1 行名字，第 2 行时间），从快到慢
// Leaderboard file: two lines per player (name, then time), fastest first
// (an old file with only one record still works: it is a list of one)
#define BEST_RECORD_FILE "highscore.txt"

// 文件里最多保存多少个玩家
// Maximum number of players kept in the file
#define MAX_SAVED_SCORES 10

// 排行榜还不够 4 个真实玩家时，空位用这些默认名字和时间（秒）
// Default names and times (seconds) for the empty places while there are less than 4 real players
static const char* DEFAULT_NAMES[GHOST_COUNT] = { "ACE", "BLAZE", "COMET", "DASH" };
static const float DEFAULT_TIMES[GHOST_COUNT] = { 48.0f, 51.0f, 54.0f, 57.0f };


// Walls ----------------------------------------------------------------------
// Radius of the curves at the corners of the walls (pixels). Bigger: rounder corners
#define WALL_CORNER_RADIUS 128.0f
// Holes in the walls of the map smaller than this are closed (pixels)
#define WALL_JOIN_DISTANCE 80.0f
// Collision lines of the walls (the real look will come from the map)
#define WALL_LINE_THICKNESS 3.0f
#define WALL_LINE_COLOR YELLOW

// 道具 gas
// Pickup "gas": the item of the "gas" layer of the map
#define GAS_LAYER "gas"                          
#define GAS_TEXTURE_FILE "Assets/Mapa_Tiled/gas.png"
#define GAS_SPRITE_HEIGHT 88.0f
#define GAS_TOUCH_PADDING 16.0f                     // 碰到时立即增加的速度（m/s）→ 43 km/h
#define GAS_NITRO_AMOUNT 20.0f						// 每个 gas 加多少氮气（Car::nitro_capacity = 100）
#define GAS_POPUP_TIME 1.3f                      // "+43" 停留的时间（秒）
#define GAS_SPEED_BOOST 8.0f

ModuleGame::ModuleGame(Application* app, bool start_enabled) : Module(app, start_enabled)
{
	walls = NULL;
	car = NULL;
	show_help = false;
	race_state = RaceState::WAITING;
	countdown = 0.0f;
	go_timer = 0.0f;
	countdown_fx = 0;
	engine_fx = 0;
	engine_volume = 0.0f;
	skid_loop = 0;
	nitro_start_fx = 0;
	nitro_loop = 0;
	nitro_volume = 0.0f;
	nitro_time = 0.0f;
	skid_volume = 0.0f;
	music_loop = 0;
	music_volume = 0.0f;
	music_playing = false;
	goal_fx = 0;
	for (int i = 0; i < 3; ++i)
		crash_fx[i] = 0;
	last_crash = -1;
	crash_cooldown = 0.0f;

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
	time_trial = false;
	has_replay = false;
	replay_time = 0.0f;
	best_name = "";
	best_time = 0.0f;
	has_best = false;
	prev_best_name = "";
	prev_best_time = 0.0f;
	has_prev_best = false;

	// 幽灵对手
		// Ghost rivals
	for (int i = 0; i < GHOST_COUNT; ++i)
	{
		ghost_name[i] = "";
		ghost_time[i] = 0.0f;
		ghost_live[i] = 0.0f;
		ghost_gap[i] = 0.0f;
	}
	lap_length = 0.0f;
	has_lap_length = false;
	player_position = 0;
	last_position = 0;
	position_flash = 0.0f;

	// 道具 gas
	gas_flash = 0.0f;
	gas_texture = Texture2D{ 0 };
	gas_positions.clear();
	gas_taken.clear();
	gas_popups.clear();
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

	// 赛道长度估算：所有墙线的总长 / 2 ≈ 赛道中心线的长度（内墙 + 外墙）
		// 只用来把"已跑距离"换成进度百分比，冲线时会被真实距离校准
		// Lap length: total length of the walls / 2 (inner wall + outer wall)
	float walls_length = 0.0f;
	for (const std::vector<Vector2>& line : wall_lines)
	{
		for (int i = 0; i + 1 < (int)line.size(); ++i)
		{
			float dx = line[i + 1].x - line[i].x;
			float dy = line[i + 1].y - line[i].y;
			walls_length += sqrtf(dx * dx + dy * dy);
		}
	}
	lap_length = walls_length / 2.0f;
	has_lap_length = (lap_length > 1.0f);
	LOG("Lap length (from the walls): %.0f px", lap_length);

	if (!player_skin.Load("Assets/Texture/car_body.png",
		"Assets/Texture/tire_left.png", "Assets/Texture/tire_right.png",
		"Assets/Texture/tire_left.png", "Assets/Texture/tire_right.png"))
		LOG("Could not load the car skin: the car is drawn with rectangles");

	countdown_fx = App->audio->LoadFx("Assets/Audio/Fx/231count.wav");
	engine_fx = App->audio->LoadFx("Assets/Audio/Fx/arranqueMotor.wav");
	goal_fx = App->audio->LoadFx("Assets/Audio/Fx/goal.wav");
	skid_loop = App->audio->LoadLoop("Assets/Audio/Fx/derrape_loop.wav");
	nitro_start_fx = App->audio->LoadFx("Assets/Audio/Fx/nitro_start.wav");
	nitro_loop = App->audio->LoadLoop("Assets/Audio/Fx/nitro_loop.wav");
	crash_fx[0] = App->audio->LoadFx("Assets/Audio/Fx/carCrash1.wav");
	crash_fx[1] = App->audio->LoadFx("Assets/Audio/Fx/carCrash2.wav");
	crash_fx[2] = App->audio->LoadFx("Assets/Audio/Fx/carCrash3.wav");
	music_loop = App->audio->LoadLoop("Assets/Audio/Music/tokyoDrift_loop.wav");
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
	// 把 gas 图层里的每个格子读成一个加速点，并加载 gas.png
	//Treat each cell in the 'gas' layer as an acceleration point, and load 'gas.png'.
	LoadGasPickups();
	FindStartPositions();
	LoadReplay();
	ResetCar(true);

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

void ModuleGame::ResetCar(bool show_menu)
{
	if (car != NULL)
	{
		car->Destroy(App->physics);
		delete car;
	}

	// The player starts last: the position farthest from the finish line
	const Vector2& start = start_positions.back();
	car = new Car(App->physics, (int)start.x, (int)start.y, &player_skin);
	race_state = show_menu ? RaceState::MODE_SELECT : RaceState::WAITING;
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
	run_replay.clear();

	// 每一局重新生成 3 个幽灵的成绩
	// New ghost times for every race
	CreateGhosts();
	// 加油点全部放回去，飘字清掉
	// All pickups come back, and the floating texts are cleared
	gas_taken.assign(gas_positions.size(), false);
	gas_popups.clear();

	App->audio->StopFx(countdown_fx);
	App->audio->StopFx(engine_fx);
	App->audio->StopMusic();
	App->audio->StopLoop(skid_loop);
	skid_volume = 0.0f;
	StopNitroSound();
	for (int i = 0; i < 3; ++i)
		App->audio->StopFx(crash_fx[i]);
	crash_cooldown = 0.0f;
	App->audio->StopLoop(music_loop);
	music_volume = 0.0f;
	music_playing = false;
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
	if (IsKeyPressed(KEY_R) && race_state != RaceState::FINISHED && race_state != RaceState::MODE_SELECT)
		ResetCar();

	// P: show / hide the controls
	if (IsKeyPressed(KEY_P) && race_state != RaceState::FINISHED)
		show_help = !show_help;

	// Before the GO the car gets no forces, so it does not move
	float dt = GetFrameTime();
	switch (race_state)
	{
	case RaceState::MODE_SELECT:
		UpdateModeMenu();
		break;
	
	case RaceState::WAITING:
		// M: back to the menu to change the mode
		if (IsKeyPressed(KEY_M))
		{
			race_state = RaceState::MODE_SELECT;
			break;
		}

		if (IsKeyPressed(KEY_SPACE))
		{
			race_state = RaceState::COUNTDOWN;
			countdown = COUNTDOWN_TIME;
			App->audio->PlayFx(countdown_fx);
			App->audio->PlayFx(engine_fx);
		}
		break;

	case RaceState::COUNTDOWN:
		countdown -= dt;
		if (countdown <= 0.0f)
		{
			race_state = RaceState::RACING;
			go_timer = GO_TEXT_TIME;
			App->audio->StopFx(engine_fx);
			App->audio->PlayMusic("Assets/Audio/Music/coche.wav");
			engine_volume = 0.0f;
			App->audio->SetMusicLevel(0.0f);
			App->audio->SetLoopLevel(skid_loop, 0.0f);
			App->audio->PlayLoop(skid_loop);
			music_volume = 0.0f;
			App->audio->SetLoopLevel(music_loop, 0.0f);
			App->audio->PlayLoop(music_loop);
			music_playing = true;
			// would count from the moment the program was launched)
			start_time = (float)GetTime();
			distance_travelled = 0.0f;
			has_last_position = false;
		}
		break;

	case RaceState::RACING:
		car->Update();
		RecordReplay();
		UpdateEngineSound(dt);
		UpdateSkidSound(dt);
		UpdateCrashSound(dt);
		if (go_timer > 0.0f)
			go_timer -= dt;
		// 道具：碰到加油点就加速
		// Pickups: touching a gas cell adds speed
		UpdateGasPickups(dt);
		//是否完成了一圈
		// 幽灵的实时时间与名次
		// Live time and place of the ghosts
		UpdateGhostRanking();

		// One lap done? (crosses the finish line)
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
				ResetCar(true);

			if (IsKeyPressed(KEY_ESCAPE))
				App->quit = true;

			if (CheckCollisionPointRec(GetMousePosition(), restart_button) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
				ResetCar(true);

			if (CheckCollisionPointRec(GetMousePosition(), quit_button) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
				App->quit = true;
		}
		break;

	}

	UpdateNitroSound(dt);
	UpdateBackgroundMusic(dt);      // fade in / fade out de la música


	// Draw (world pixels) ------------------------------------------------------
	const Camera2D& camera = App->renderer->camera_2d;

	map.DrawImageLayer("Map", camera, true);
	map.DrawLayer("Meta", camera);
	DrawWalls();
	DrawGas();
	DrawReplayGhost();
	car->Draw();
	// 注意：DrawGasFloatingTexts() 必须在 DrawHud() 里画（屏幕坐标），
	// 放在这里会用世界坐标，右下角的框会被镜头放大/跑偏
	// NOTE: DrawGasFloatingTexts() is called from DrawHud() (screen pixels)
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

// silence when the car is stopped, full volume at top speed
void ModuleGame::UpdateEngineSound(float dt)
{
	float ratio = fabsf(car->GetSpeed()) / Car::top_speed;   // 0.0 .. 1.0
	if (ratio > 1.0f)
		ratio = 1.0f;                                        // nitro: don't go over the maximum

	float target = ENGINE_VOLUME_MAX * powf(ratio, ENGINE_VOLUME_CURVE);

	// Move little by little towards the target: no sudden jumps
	float step = ENGINE_VOLUME_SMOOTH * dt;
	if (step > 1.0f)
		step = 1.0f;
	engine_volume += (target - engine_volume) * step;

	if (engine_volume < 0.01f)
		engine_volume = 0.0f;                                // stopped, completely silent

	App->audio->SetMusicLevel(engine_volume, 0.8f + 0.4f * ratio);
}

// Skid: silent unless drifting. The faster the louder and the higher the pitch
void ModuleGame::UpdateSkidSound(float dt)
{
	float ratio = (car->GetSpeed() - SKID_MIN_SPEED) / (Car::top_speed - SKID_MIN_SPEED);
	if (ratio < 0.0f)
		ratio = 0.0f;
	if (ratio > 1.0f)
		ratio = 1.0f;

	float target = 0.0f;
	if (car->IsDrifting())
		target = SKID_VOLUME_MIN + (SKID_VOLUME_MAX - SKID_VOLUME_MIN) * powf(ratio, 0.7f);

	// Rises fast and falls slower: no sudden jumps
	float rate = (target > skid_volume) ? SKID_ATTACK : SKID_RELEASE;
	float step = rate * dt;
	if (step > 1.0f)
		step = 1.0f;
	skid_volume += (target - skid_volume) * step;

	if (skid_volume < 0.01f)
		skid_volume = 0.0f;

	App->audio->SetLoopLevel(skid_loop, skid_volume, 0.9f + 0.25f * ratio);
}

// Crash against a wall: a random sound, louder the harder the hit (speed towards the wall)
void ModuleGame::UpdateCrashSound(float dt)
{
	if (crash_cooldown > 0.0f)
		crash_cooldown -= dt;

	float impact = 0.0f;
	if (!car->TakeWallImpact(impact))
		return;                                 // no new crash this frame

	// Rubbing the wall makes no sound, nor a second sound right after the first
	if (impact < CRASH_MIN_IMPACT || crash_cooldown > 0.0f)
		return;
	crash_cooldown = CRASH_COOLDOWN;

	// Strength 0..1
	float t = (impact - CRASH_MIN_IMPACT) / (CRASH_MAX_IMPACT - CRASH_MIN_IMPACT);
	if (t > 1.0f)
		t = 1.0f;
	t = powf(t, CRASH_CURVE);

	// The volume goes up in equal steps of loudness, the way we hear it
	float volume = CRASH_VOLUME_MIN * powf(CRASH_VOLUME_MAX / CRASH_VOLUME_MIN, t);

	// Random sound, never the same twice in a row
	int pick = GetRandomValue(0, 2);
	if (pick == last_crash)
		pick = (pick + 1 + GetRandomValue(0, 1)) % 3;
	last_crash = pick;

	// Harder crash = a bit deeper. A small random change so no two crashes sound the same
	float pitch = 1.05f - 0.12f * t + GetRandomValue(-30, 30) / 1000.0f;

	App->audio->SetFxVolume(crash_fx[pick], volume);
	App->audio->SetFxPitch(crash_fx[pick], pitch);
	App->audio->PlayFx(crash_fx[pick]);
}

// Nitro: sounds only while it is really burning
void ModuleGame::UpdateNitroSound(float dt)
{
	const bool burning = race_state == RaceState::RACING && car->IsUsingNitro();

	if (burning)
	{
		if (nitro_volume <= 0.0f)
		{
			nitro_time = 0.0f;
			App->audio->SetLoopLevel(nitro_loop, 0.0f);
			App->audio->PlayLoop(nitro_loop);
			App->audio->PlayFx(nitro_start_fx);
		}
		nitro_volume = MIN(1.0f, nitro_volume + dt / NITRO_ATTACK_TIME);
	}
	else
	{
		if (nitro_volume <= 0.0f)
			return;

		nitro_volume -= dt / NITRO_RELEASE_TIME;
		if (nitro_volume <= 0.0f)
		{
			StopNitroSound();
			return;
		}
	}

	nitro_time += dt;
	const float loop_fade = sinf(MIN(1.0f, nitro_time / NITRO_LOOP_FADE_TIME) * PI / 2.0f);
	const float speed_ratio = MIN(1.0f, fabsf(car->GetSpeed()) / Car::top_speed);
	const float volume = NITRO_VOLUME * nitro_volume;

	App->audio->SetFxVolume(nitro_start_fx, volume);
	App->audio->SetLoopLevel(nitro_loop, volume * loop_fade, 0.95f + 0.15f * speed_ratio);
}

void ModuleGame::StopNitroSound()
{
	App->audio->StopFx(nitro_start_fx);
	App->audio->StopLoop(nitro_loop);
	nitro_volume = 0.0f;
}

// Background music: fades in after the GO, fades out when the lap ends
void ModuleGame::UpdateBackgroundMusic(float dt)
{
	if (!music_playing)
		return;

	float target = (race_state == RaceState::RACING) ? MUSIC_VOLUME : 0.0f;
	float speed = MUSIC_VOLUME / ((target > music_volume) ? MUSIC_FADE_IN_TIME : MUSIC_FADE_OUT_TIME);   // volume per second

	if (music_volume < target)
	{
		music_volume += speed * dt;
		if (music_volume > target)
			music_volume = target;
	}
	else if (music_volume > target)
	{
		music_volume -= speed * dt;
		if (music_volume < target)
			music_volume = target;
	}

	// Faded out completely: stop the stream
	if (target == 0.0f && music_volume <= 0.0f)
	{
		App->audio->StopLoop(music_loop);
		music_playing = false;
		return;
	}

	App->audio->SetLoopLevel(music_loop, music_volume);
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
		App->audio->StopMusic();
		App->audio->StopLoop(skid_loop);
		App->audio->PlayFx(goal_fx);
		StopNitroSound();
		LOG("Lap finished: %.3f s", lap_time);
		// 停止车辆：在同一位置重新创建车辆时，其初始速度为零，
		// 冲线：幽灵的成绩就是它们真正的成绩，名次锁定
		// At the finish line the ghosts show their real time and the place is locked
		player_position = 1;
		for (int i = 0; i < GHOST_COUNT; ++i)
		{
			ghost_live[i] = ghost_time[i];
			ghost_gap[i] = lap_time - ghost_time[i];
			if (ghost_time[i] < lap_time)
				player_position++;
		}
		last_position = player_position;

		// 用这一圈的真实距离校准赛道长度
		// Calibrate the lap length with the real distance of this lap
		lap_length = distance_travelled;
		has_lap_length = (lap_length > 1.0f);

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
	const float button_height = 66.0f;
	const float gap = 40.0f;
	const float y = SCREEN_HEIGHT - 154.0f;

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
		// 名次的大字
		// Big place of the player
		const char* place = "5TH PLACE";
		Color place_color = LIGHTGRAY;
		if (player_position == 1)
		{
			place = "CHAMPION";
			place_color = YELLOW;
		}
		else if (player_position == 2)
		{
			place = "2ND PLACE";
			place_color = RAYWHITE;
		}
		else if (player_position == 3)
		{
			place = "3RD PLACE";
			place_color = ORANGE;
		}
		else if (player_position == 4)
		{
			place = "4TH PLACE";
			place_color = LIGHTGRAY;
		}

		DrawText(place, center_x - MeasureText(place, 56) / 2, 270, 56, place_color);

		// 5 行完整排名（你 + 排行榜前 4 名）
		// The 5 rows of the final ranking (you + the top 4 of the leaderboard)
		DrawRankingTable(center_x, 332);

		// 个人纪录：单独一个金色边框的面板，和名次表明显区分
		// Personal record: its own gold panel, clearly different from the ranking
		const int panel_width = 620;
		const int panel_height = 68;
		const int panel_x = center_x - panel_width / 2;
		const int panel_y = 490;
		const int panel_right = panel_x + panel_width - 22;

		const bool beaten = record_beaten;
		const Color accent = beaten ? GOLD : Color{ 150, 135, 85, 255 };

		// 底色 + 边框 + 左侧的金色竖条
		// Background + border + gold bar on the left
		DrawRectangle(panel_x, panel_y, panel_width, panel_height, Color{ 30, 27, 14, 245 });
		DrawRectangleLinesEx(Rectangle{ (float)panel_x, (float)panel_y, (float)panel_width, (float)panel_height },
			3.0f, accent);
		DrawRectangle(panel_x + 3, panel_y + 3, 6, panel_height - 6, accent);

		DrawText("PERSONAL BEST", panel_x + 22, panel_y + 8, 20, accent);

		if (has_best)
		{
			// 左边：纪录保持者的名字
			// Left: name of the record holder
			DrawText(best_name.c_str(), panel_x + 22, panel_y + 30, 28, RAYWHITE);

			// 右上：纪录时间（右对齐，避免和名字撞）
			// Top right: the record time, right aligned
			const char* best_str = FormatLapTime(best_time);
			DrawText(best_str, panel_right - MeasureText(best_str, 34), panel_y + 6, 34, beaten ? GOLD : RAYWHITE);

			// 右下：比上一次快 / 慢多少秒
			// Bottom right: how many seconds faster / slower than the previous record
			const char* badge = "FIRST RECORD!";
			Color badge_color = GREEN;
			if (beaten && has_prev_best)
			{
				badge = TextFormat("-%.3f s FASTER", prev_best_time - lap_time);
			}
			else if (!beaten)
			{
				badge = TextFormat("+%.3f s SLOWER", lap_time - best_time);
				badge_color = ORANGE;
			}

			const int badge_font = 20;
			const int badge_w = MeasureText(badge, badge_font) + 20;
			const int badge_x = panel_right - badge_w;
			const int badge_y = panel_y + 42;

			DrawRectangle(badge_x, badge_y, badge_w, 22, Color{ 0, 0, 0, 150 });
			DrawText(badge, badge_x + 10, badge_y + 2, badge_font, badge_color);
		}
		else
		{
			DrawText("NO RECORD YET - THIS IS YOUR FIRST LAP", panel_x + 22, panel_y + 30, 22, LIGHTGRAY);
		}

		// Buttons
		DrawButton(restart_button, "RESTART");
		DrawButton(quit_button, "QUIT");

		const char* hint = "R: restart     ESC: quit";
		DrawText(hint, center_x - MeasureText(hint, 20) / 2, (int)restart_button.y + 74, 20, LIGHTGRAY);
	}
}

// Time trial -------------------------------------------------------------------------

// Position of the 2 buttons of the mode menu (screen pixels)
#define MODE_BUTTON_WIDTH 460.0f
#define MODE_BUTTON_HEIGHT 80.0f

static Rectangle ModeButtonRect(int index)
{
	return Rectangle{ SCREEN_WIDTH / 2.0f - MODE_BUTTON_WIDTH / 2.0f, 320.0f + index * 160.0f, MODE_BUTTON_WIDTH, MODE_BUTTON_HEIGHT };
}

// Same look as the buttons of the results screen: yellow when it is the selected one
static void DrawModeButton(Rectangle rect, const char* label, bool selected)
{
	DrawRectangleRec(rect, selected ? YELLOW : Color{ 40, 40, 40, 230 });
	DrawRectangleLinesEx(rect, 3.0f, selected ? RAYWHITE : YELLOW);

	int font_size = 32;
	int width = MeasureText(label, font_size);
	DrawText(label, (int)(rect.x + (rect.width - width) / 2.0f),
		(int)(rect.y + (rect.height - font_size) / 2.0f), font_size,
		selected ? BLACK : RAYWHITE);
}

// W / S (or arrows) change the mode, ENTER / SPACE or a click confirm
void ModuleGame::UpdateModeMenu()
{
	if (IsKeyPressed(KEY_W) || IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_S) || IsKeyPressed(KEY_DOWN))
		time_trial = !time_trial;

	// Mouse: the button under the pointer gets selected, a click confirms
	Vector2 mouse = GetMousePosition();
	Vector2 moved = GetMouseDelta();
	for (int i = 0; i < 2; ++i)
	{
		if (!CheckCollisionPointRec(mouse, ModeButtonRect(i)))
			continue;

		if (moved.x != 0.0f || moved.y != 0.0f)
			time_trial = (i == 1);

		if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
		{
			time_trial = (i == 1);
			race_state = RaceState::WAITING;
			return;
		}
	}

	if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) || IsKeyPressed(KEY_SPACE))
		race_state = RaceState::WAITING;
}

void ModuleGame::DrawModeMenu() const
{
	// Dark layer over the whole screen, like the results screen
	DrawRectangle(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, Color{ 0, 0, 0, 210 });

	const int center_x = SCREEN_WIDTH / 2;

	const char* title = "SELECT MODE";
	DrawText(title, center_x - MeasureText(title, 40) / 2, 200, 40, RAYWHITE);

	Rectangle normal_button = ModeButtonRect(0);
	Rectangle trial_button = ModeButtonRect(1);
	DrawModeButton(normal_button, "NORMAL", !time_trial);
	DrawModeButton(trial_button, "TIME TRIAL", time_trial);

	// Under every button: what it is
	const char* normal_text = "STANDARD LAP, NO GHOST";
	DrawText(normal_text, center_x - MeasureText(normal_text, 20) / 2, (int)(normal_button.y + normal_button.height) + 16, 20, LIGHTGRAY);

	const char* trial_text = "NO GHOST YET - SET A NEW RECORD TO CREATE ONE";
	Color trial_color = LIGHTGRAY;
	if (has_replay)
	{
		trial_text = TextFormat("RACE THE GHOST OF %s  %s", best_name.c_str(), FormatLapTime(replay_time));
		trial_color = YELLOW;
	}
	DrawText(trial_text, center_x - MeasureText(trial_text, 20) / 2, (int)(trial_button.y + trial_button.height) + 16, 20, trial_color);

	const char* hint = "W / S: choose        ENTER or SPACE: confirm";
	DrawText(hint, center_x - MeasureText(hint, 20) / 2, (int)(trial_button.y + trial_button.height) + 90, 20, LIGHTGRAY);
}

// While racing: remember where the car is, 30 times per second
void ModuleGame::RecordReplay()
{
	float elapsed = (float)GetTime() - start_time;
	if (!run_replay.empty() && elapsed - run_replay.back().time < REPLAY_SAMPLE_INTERVAL)
		return;

	CarSample sample;
	sample.time = elapsed;
	car->GetPosition(sample.x, sample.y);
	sample.angle = car->chassis->body->GetAngle();
	sample.steer = car->steer_angle;
	run_replay.push_back(sample);
}

// Where the ghost is at t seconds after the GO (between two recorded moments)
bool ModuleGame::GetReplaySample(float t, CarSample& out) const
{
	if (best_replay.empty())
		return false;

	if (t <= best_replay.front().time)
	{
		out = best_replay.front();
		return true;
	}
	if (t >= best_replay.back().time)
	{
		out = best_replay.back();
		return true;
	}

	// First moment after t
	std::vector<CarSample>::const_iterator next = std::upper_bound(best_replay.begin(), best_replay.end(), t,
		[](float value, const CarSample& sample) { return value < sample.time; });
	const CarSample& b = *next;
	const CarSample& a = *(next - 1);

	float k = (t - a.time) / (b.time - a.time);
	out.time = t;
	out.x = a.x + (b.x - a.x) * k;
	out.y = a.y + (b.y - a.y) * k;
	out.angle = a.angle + (b.angle - a.angle) * k;
	out.steer = a.steer + (b.steer - a.steer) * k;
	return true;
}

// Transparent car: waits on the grid until the GO, then drives its lap. It is only a drawing:
// no physics body (the player can not hit it) and no sound
void ModuleGame::DrawReplayGhost() const
{
	if (!time_trial || !has_replay)
		return;

	float t = 0.0f;
	if (race_state == RaceState::RACING)
	{
		t = (float)GetTime() - start_time;
		if (t > replay_time)
			return;                 // the ghost already finished its lap
	}
	else if (race_state != RaceState::WAITING && race_state != RaceState::COUNTDOWN)
		return;

	CarSample sample;
	if (GetReplaySample(t, sample))
		Car::DrawGhost(&player_skin, sample, GHOST_ALPHA);
}

// ghost.dat: "GHT1", lap time, number of moments, and the moments
void ModuleGame::SaveReplay() const
{
	std::ofstream file(REPLAY_FILE, std::ios::binary);
	if (!file.is_open())
	{
		LOG("Could not save the ghost in %s", REPLAY_FILE);
		return;
	}

	const char magic[4] = { 'G', 'H', 'T', '1' };
	unsigned int count = (unsigned int)best_replay.size();
	file.write(magic, 4);
	file.write((const char*)&replay_time, sizeof(float));
	file.write((const char*)&count, sizeof(unsigned int));
	file.write((const char*)best_replay.data(), count * sizeof(CarSample));
	file.close();

	LOG("Ghost saved: %d moments, %.3f s", (int)count, replay_time);
}

// The ghost only counts if it is the lap of the best time of the leaderboard
void ModuleGame::LoadReplay()
{
	has_replay = false;
	best_replay.clear();

	std::ifstream file(REPLAY_FILE, std::ios::binary);
	if (!file.is_open() || !has_best)
		return;

	char magic[4] = { 0, 0, 0, 0 };
	float duration = 0.0f;
	unsigned int count = 0;
	file.read(magic, 4);
	file.read((char*)&duration, sizeof(float));
	file.read((char*)&count, sizeof(unsigned int));

	if (!file || magic[0] != 'G' || magic[1] != 'H' || magic[2] != 'T' || magic[3] != '1')
		return;
	if (count < 2 || count > REPLAY_MAX_SAMPLES)
		return;

	// highscore.txt keeps a few decimals only: compare with a small margin
	if (fabsf(duration - best_time) > 0.001f)
		return;

	std::vector<CarSample> samples(count);
	file.read((char*)samples.data(), count * sizeof(CarSample));
	if (!file)
		return;

	best_replay = samples;
	replay_time = duration;
	has_replay = true;
	LOG("Ghost loaded: %d moments, %.3f s", (int)count, duration);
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

	// 每两行一个玩家：名字 + 时间
	// Two lines per player: name + time
	leaderboard.clear();
	std::string name;
	std::string time_line;
	while (std::getline(file, name) && std::getline(file, time_line))
	{
		if (!name.empty() && name.back() == '\r')
			name.pop_back();

		float time = (float)atof(time_line.c_str());
		if (name.empty() || time <= 0.0f)
			continue;

		leaderboard.push_back(ScoreEntry{ name, time });
	}
	file.close();

	std::sort(leaderboard.begin(), leaderboard.end(),
		[](const ScoreEntry& a, const ScoreEntry& b) { return a.time < b.time; });
	if ((int)leaderboard.size() > MAX_SAVED_SCORES)
		leaderboard.resize(MAX_SAVED_SCORES);

	// 最佳成绩 = 排行榜第 1 名
	// Best record = first of the leaderboard
	has_best = !leaderboard.empty();
	if (has_best)
	{
		best_name = leaderboard[0].name;
		best_time = leaderboard[0].time;
	}

	LOG("Leaderboard loaded: %d players", (int)leaderboard.size());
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

	for (const ScoreEntry& entry : leaderboard)
		file << entry.name << "\n" << entry.time << "\n";
	file.close();

	LOG("Leaderboard saved: %d players", (int)leaderboard.size());
	return true;
}

// 结算页按回车：和上一次的成绩比较，只有更快才覆盖
// ENTER on the results screen: only a faster time overwrites the saved record
void ModuleGame::SubmitRecord()
{
	if (player_name.empty())
		player_name = "PLAYER";

	// 先把之前的第 1 名留下来，结算页要显示"比它快多少"
	// Keep the previous record first: the results screen shows the difference
	prev_best_name = best_name;
	prev_best_time = best_time;
	has_prev_best = has_best;
	record_beaten = (!has_best || lap_time < best_time);

	// 排行榜：同一个名字只保留最好的一次
	// Leaderboard: one entry per name, only its best time
	bool changed = false;
	bool found = false;
	for (ScoreEntry& entry : leaderboard)
	{
		if (entry.name == player_name)
		{
			found = true;
			if (lap_time < entry.time)
			{
				entry.time = lap_time;
				changed = true;
			}
		}
	}
	if (!found)
	{
		leaderboard.push_back(ScoreEntry{ player_name, lap_time });
		changed = true;
	}

	std::sort(leaderboard.begin(), leaderboard.end(),
		[](const ScoreEntry& a, const ScoreEntry& b) { return a.time < b.time; });
	if ((int)leaderboard.size() > MAX_SAVED_SCORES)
		leaderboard.resize(MAX_SAVED_SCORES);

	has_best = !leaderboard.empty();
	if (has_best)
	{
		best_name = leaderboard[0].name;
		best_time = leaderboard[0].time;
	}

	// 只有排行榜变了才写文件
	// The file is only written when the leaderboard changed
	if (changed)
		SaveBestRecord();

	// New best time: this lap is the new ghost of the time trial
	if (record_beaten)
	{
		best_replay = run_replay;
		replay_time = lap_time;
		has_replay = true;
		SaveReplay();
	}

	name_submitted = true;
	LOG("Record submitted: %s %.3f s (beaten: %d)", player_name.c_str(), lap_time, (int)record_beaten);
}

// 每局的 4 个对手 = 排行榜前 4 名（真实玩家的名字和成绩），不够时用默认的名字和时间补上
// The 4 rivals of every race = the top 4 of the leaderboard (real names and times),
// with the default names and times for the empty places. Sorted from the fastest to the slowest
void ModuleGame::CreateGhosts()
{
	std::vector<ScoreEntry> rivals;

	for (int i = 0; i < (int)leaderboard.size() && (int)rivals.size() < GHOST_COUNT; ++i)
		rivals.push_back(leaderboard[i]);

	for (int i = 0; (int)rivals.size() < GHOST_COUNT; ++i)
		rivals.push_back(ScoreEntry{ DEFAULT_NAMES[i], DEFAULT_TIMES[i] });

	std::sort(rivals.begin(), rivals.end(),
		[](const ScoreEntry& a, const ScoreEntry& b) { return a.time < b.time; });

	for (int i = 0; i < GHOST_COUNT; ++i)
	{
		ghost_name[i] = rivals[i].name;
		ghost_time[i] = rivals[i].time;
		ghost_live[i] = 0.0f;
		ghost_gap[i] = 0.0f;
	}

	player_position = 0;
	last_position = 0;
	position_flash = 0.0f;

	LOG("Rivals this race: %s %.3f / %s %.3f / %s %.3f / %s %.3f",
		ghost_name[0].c_str(), ghost_time[0], ghost_name[1].c_str(), ghost_time[1],
		ghost_name[2].c_str(), ghost_time[2], ghost_name[3].c_str(), ghost_time[3]);
}

// 幽灵的"实时时间" = 它的整圈时间 × 你现在的进度（同一位置的时间对比）
// Ghost live time = its lap time × your progress (its time at the place you are now)
void ModuleGame::UpdateGhostRanking()
{
	float elapsed = (float)GetTime() - start_time;

	float progress = 0.0f;
	if (has_lap_length && lap_length > 1.0f)
		progress = distance_travelled / lap_length;
	if (progress > 1.0f)
		progress = 1.0f;

	// 起步的前 2 秒不排名（距离都接近 0），赛道长度未知时也不排名
	if (elapsed < 2.0f || !has_lap_length || lap_length <= 1.0f)
	{
		player_position = 0;
		for (int i = 0; i < GHOST_COUNT; ++i)
		{
			ghost_live[i] = ghost_time[i] * progress;
			ghost_gap[i] = 0.0f;
		}
		return;
	}

	player_position = 1;
	for (int i = 0; i < GHOST_COUNT; ++i)
	{
		ghost_live[i] = ghost_time[i] * progress;
		ghost_gap[i] = elapsed - ghost_live[i];   // > 0: the ghost is ahead of you
		if (ghost_live[i] < elapsed)
			player_position++;
	}

	// 名次变了：亮一下
	if (last_position != 0 && player_position != last_position)
		position_flash = 1.0f;
	last_position = player_position;

	if (position_flash > 0.0f)
		position_flash -= GetFrameTime();
}

// 把 4 个对手和你排成 5 行（时间小的在前；时间一样时你在前面）
// The 5 rows of the ranking: 4 rivals + you, small time first, you win the ties
void ModuleGame::BuildRanking(std::vector<RankingRow>& rows) const
{
	rows.clear();

	float elapsed = (race_state == RaceState::FINISHED) ? lap_time : ((float)GetTime() - start_time);
	if (elapsed < 0.0f)
		elapsed = 0.0f;

	for (int i = 0; i < GHOST_COUNT; ++i)
	{
		RankingRow row;
		row.time = ghost_live[i];
		row.ghost = i;
		rows.push_back(row);
	}

	RankingRow player;
	player.time = elapsed;
	player.ghost = -1;
	rows.push_back(player);

	std::sort(rows.begin(), rows.end(), [](const RankingRow& a, const RankingRow& b)
		{
			if (a.time == b.time)
				return a.ghost < b.ghost;
			return a.time < b.time;
		});
}

// 差值的写法：+0.86 = 落后 0.86 秒，-1.24 = 领先 1.24 秒
const char* ModuleGame::FormatGap(float seconds)
{
	return TextFormat("%+.2f", seconds);
}

// 右上角：4 个对手 + 你的实时排名
// Top right corner: the live ranking of the 4 rivals and you
void ModuleGame::DrawGhostPanel()
{
	std::vector<RankingRow> rows;
	BuildRanking(rows);

	const int panel_x = SCREEN_WIDTH - 440;
	const int panel_y = 18;
	const int panel_width = 420;
	const int row_height = 30;
	const int panel_height = 16 + row_height * (GHOST_COUNT + 1);

	DrawRectangle(panel_x, panel_y, panel_width, panel_height, Color{ 0, 0, 0, 150 });
	DrawRectangleLinesEx(Rectangle{ (float)panel_x, (float)panel_y, (float)panel_width, (float)panel_height },
		2.0f, YELLOW);

	bool flash = (position_flash > 0.0f) && (((int)(position_flash * 10.0f)) % 2 == 0);
	// 已经跑完单圈的幽灵：它的整圈时间已经过去了，时间冻结在它的最终成绩
	// Ghosts that already finished their lap: the time is frozen at their final result
	const float elapsed = (float)GetTime() - start_time;

	std::vector<bool> finished(rows.size(), false);
	std::vector<float> shown(rows.size(), 0.0f);

	for (int i = 0; i < (int)rows.size(); ++i)
	{
		bool is_p = (rows[i].ghost < 0);
		finished[i] = !is_p && (elapsed >= ghost_time[rows[i].ghost]);
		shown[i] = finished[i] ? ghost_time[rows[i].ghost] : rows[i].time;
	}

	for (int i = 0; i < (int)rows.size(); ++i)
	{
		const RankingRow& row = rows[i];
		bool is_player = (row.ghost < 0);
		int row_y = panel_y + 8 + i * row_height;

		if (is_player)
			DrawRectangle(panel_x + 3, row_y - 2, panel_width - 6, row_height - 2, Color{ 80, 70, 0, 160 });
		else if (finished[i])
			DrawRectangle(panel_x + 3, row_y - 2, panel_width - 6, row_height - 2, Color{ 60, 140, 85, 160 });

		Color color = is_player ? YELLOW : LIGHTGRAY;
		if (is_player && flash)
			color = RAYWHITE;
		if (finished[i])
			color = Color{ 200, 255, 210, 255 };

		DrawText(TextFormat("%d", i + 1), panel_x + 12, row_y, 22, color);

		std::string name = is_player
			? (name_submitted ? player_name : std::string("YOU"))
			: ghost_name[row.ghost];

		// 名字太长就截断：名字列的右边界是时间列的 x - 10
		// Cut the name if it is too long: the column ends 10 px before the time column
		const int name_max_w = (185 - 40) - 10;
		while (name.size() > 1 && MeasureText(name.c_str(), 22) > name_max_w)
			name.pop_back();

		DrawText(name.c_str(), panel_x + 40, row_y, 22, color);

		DrawText(FormatLapTime(shown[i]), panel_x + 185, row_y, 22, color);

		// 第 4 列：与前一名的间隔（F1 计时塔口径），第一名显示 LEADER
		// 4th column: interval to the car ahead (like the F1 timing tower)
		// 右对齐：文字的右边缘固定在面板内边距处，长一点的数字也不会出框
		// Right aligned: the right edge is fixed inside the panel, so nothing overflows
		const int gap_font = 22;
		const int gap_right = panel_x + panel_width - 16;
		const char* gap_text = (i == 0) ? "LEADER" : FormatGap(shown[i] - shown[i - 1]);
		DrawText(gap_text, gap_right - MeasureText(gap_text, gap_font), row_y, gap_font, color);
	}
}


// 结算页：5 行完整排名（名次 / 名字 / 时间 / 与你的差）
// Results screen: the 5 rows of the final ranking
void ModuleGame::DrawRankingTable(int center_x, int y)
{
	std::vector<RankingRow> rows;
	BuildRanking(rows);

	float my_time = 0.0f;
	for (int i = 0; i < (int)rows.size(); ++i)
	{
		if (rows[i].ghost < 0)
			my_time = rows[i].time;
	}

	const int width = 560;
	const int row_height = 30;
	const int x = center_x - width / 2;

	for (int i = 0; i < (int)rows.size(); ++i)
	{
		const RankingRow& row = rows[i];
		bool is_player = (row.ghost < 0);
		int row_y = y + i * row_height;

		if (is_player)
			DrawRectangle(x, row_y - 4, width, row_height - 4, Color{ 70, 60, 0, 170 });

		Color color = is_player ? YELLOW : LIGHTGRAY;

		DrawText(TextFormat("%d", i + 1), x + 16, row_y, 24, color);

		const char* name = is_player ? player_name.c_str() : ghost_name[row.ghost].c_str();
		DrawText(name, x + 64, row_y, 24, color);

		DrawText(FormatLapTime(row.time), x + 250, row_y, 24, color);

		if (!is_player)
			DrawText(FormatGap(my_time - row.time), x + 420, row_y, 24, color);
	}
}

// gas.png 在屏幕上占的宽高（像素）：绘制和触碰判定共用，保证"看到多大就能碰多大"
// Size of gas.png on screen (pixels): drawing and the touch test share it
static Vector2 GasSpriteSize(const Texture2D& texture, float target_height)
{
	if (texture.width <= 0 || texture.height <= 0)
		return Vector2{ 60.0f, 60.0f };   // 没加载到图时画的那个方块

	const float scale = target_height / (float)texture.height;
	return Vector2{ (float)texture.width * scale, target_height };
}

// 道具 gas：先从 Tiled 的 "gas" 图层读出每个格子的中心，再加载 gas.png
// Gas pickups: read the center of every cell of the "gas" layer and load gas.png
void ModuleGame::LoadGasPickups()
{
	gas_positions = map.GetLayerTileCenters(GAS_LAYER);
	gas_taken.assign(gas_positions.size(), false);
	gas_popups.clear();

	gas_texture = LoadTexture(GAS_TEXTURE_FILE);
	if (gas_texture.width <= 0)
		LOG("Could not load %s: the gas is drawn as a green square", GAS_TEXTURE_FILE);

	LOG("Gas pickups on the map: %d", (int)gas_positions.size());
}

// 碰到加油点：立刻加速 + 在车旁边冒出一个 "+14"
// Touching a pickup: instant speed and a "+14" popping next to the car
void ModuleGame::UpdateGasPickups(float dt)
{
	// 高亮计时：吃到 gas 之后 0.8 秒，氮气条和速度数字亮一下，然后恢复
	// Highlight timer: 0.8 s after a pickup the nitro bar and the speed readout flash
	if (gas_flash > 0.0f)
	{
		gas_flash -= dt;
		if (gas_flash < 0.0f)
			gas_flash = 0.0f;
	}

	// 飘字：往上飘，时间到了就删掉
	// Floating texts: they go up and disappear
	for (int i = (int)gas_popups.size() - 1; i >= 0; --i)
	{
		gas_popups[i].timer -= dt;
		gas_popups[i].position.y -= 55.0f * dt;

		if (gas_popups[i].timer <= 0.0f)
			gas_popups.erase(gas_popups.begin() + i);
	}

	Vector2 car_pos = CarPosition();
	const Vector2 sprite = GasSpriteSize(gas_texture, GAS_SPRITE_HEIGHT);

	for (int i = 0; i < (int)gas_positions.size(); ++i)
	{
		if (gas_taken[i])
			continue;

		const Rectangle area = {
			gas_positions[i].x - sprite.x * 0.5f - GAS_TOUCH_PADDING,
			gas_positions[i].y - sprite.y * 0.5f - GAS_TOUCH_PADDING,
			sprite.x + GAS_TOUCH_PADDING * 2.0f,
			sprite.y + GAS_TOUCH_PADDING * 2.0f
		};

		// 车心落在这块矩形里就算吃到
		// The center of the car inside that rectangle = picked up
		if (!CheckCollisionPointRec(car_pos, area))
			continue;

		// 氮气满了就先别吃，这一格留着（不然加 0 很浪费）
		// If the tank is full, the pickup stays on the map instead of being wasted
		if (car->GetNitro() >= Car::nitro_capacity - 0.5f)
			continue;

		gas_taken[i] = true;

		// 主效果：加氮气，左下角的 NITRO 条就是读 car->GetNitro()，会立刻变长
		// Main effect: the nitro tank. The NITRO bar reads car->GetNitro(), so it grows at once
		float nitro_before = car->GetNitro();
		car->AddNitro(GAS_NITRO_AMOUNT);
		float nitro_after = car->GetNitro();
		float nitro_gained = nitro_after - nitro_before;

		// 用 HUD 上显示的那个整数来量：这样 "+N" 一定等于左下角速度数字跳了多少
		// Measured with the same integers the HUD shows, so "+N" is exactly the jump of that readout
		int kmh_before = (int)roundf(car->GetSpeed() * 3.6f);

		// 车身 + 4 个轮子一起沿车头方向提速。只推车身的话，轮子的抓地力（lateral grip）
		// 和关节会把一部分速度吃掉，所以感觉不到；一起提速就没有这个损耗。
		// Chassis + the 4 wheels move faster together along the front of the car.
		// Pushing only the chassis loses part of the boost to the grip and the joints.
		if (GAS_SPEED_BOOST > 0.0f && car != NULL && car->chassis != NULL && car->chassis->body != NULL)
		{
			b2Body* body = car->chassis->body;
			// 车头 = 本地 -Y（和 Car.cpp 里 GetForwardNormal 的算法一样）
			// Front of the car = local -Y (same as GetForwardNormal in Car.cpp)
			b2Vec2 forward = body->GetWorldVector(b2Vec2(0.0f, -1.0f));
			b2Vec2 bump = GAS_SPEED_BOOST * forward;

			body->SetLinearVelocity(body->GetLinearVelocity() + bump);

			for (int t = 0; t < Car::TIRE_COUNT; ++t)
			{
				if (car->tires[t].body == NULL || car->tires[t].body->body == NULL)
					continue;

				b2Body* tire = car->tires[t].body->body;
				tire->SetLinearVelocity(tire->GetLinearVelocity() + bump);
			}
		}

		int kmh_after = (int)roundf(car->GetSpeed() * 3.6f);

		// 右下角的提示：真正的氮气增量（不是写死的数字）
		// Bottom right popup: the real nitro gained, not a fixed number
		GasPopup popup;
		popup.position = Vector2{ car_pos.x, car_pos.y - 70.0f };
		popup.value = nitro_gained;                      // 右下角显示的是加了多少氮气
		popup.speed_gain = (float)(kmh_after - kmh_before);   // 顺带的车速
		popup.timer = GAS_POPUP_TIME;
		gas_popups.push_back(popup);

		// 0.8 秒内：氮气条 + 速度数字一起亮，看得见数值被加上去了
		// For 0.8 s the nitro bar and the speed readout flash, so the change is visible
		gas_flash = 0.8f;

		LOG("Gas pickup: nitro %.0f -> %.0f (+%.0f) | speed %d -> %d km/h",
			nitro_before, nitro_after, nitro_gained, kmh_before, kmh_after);
	}
}
// 画地图上还没被吃掉的加油点
// Draw the pickups that are still on the map
void ModuleGame::DrawGas()
{
	const float time = (float)GetTime();

	for (int i = 0; i < (int)gas_positions.size(); ++i)
	{
		if (gas_taken[i])
			continue;

		const float bob = sinf(time * 3.0f + (float)i) * 3.0f;
		Vector2 p = { gas_positions[i].x, gas_positions[i].y + bob };

		if (gas_texture.width > 0)
		{
			// 图片按 88 px 高缩放，画在格子中心
			// Scaled to 88px of height, centered on the cell
			const float scale = 88.0f / (float)gas_texture.height;
			DrawTextureEx(gas_texture,
				Vector2{ p.x - gas_texture.width * scale * 0.5f, p.y - gas_texture.height * scale * 0.5f },
				0.0f, scale, WHITE);
		}
		else
		{
			DrawRectangle((int)p.x - 15, (int)p.y - 15, 30, 30, Color{ 40, 255, 210, 255 });
		}
	}
}

void ModuleGame::DrawGasFloatingTexts()
{
	if (gas_popups.empty())
		return;

	// 只显示最新的一条：连着吃两个不会叠在一起
	// Only the newest one is shown: two pickups in a row do not pile up
	const GasPopup& popup = gas_popups.back();
	const float alpha = popup.timer / GAS_POPUP_TIME;

	const char* value_text = TextFormat("+%.0f", popup.value);
	const char* unit = "NITRO";
	const int big_font = 40;
	const int small_font = 22;
	const int gap = 12;

	const int value_w = MeasureText(value_text, big_font);
	const int unit_w = MeasureText(unit, small_font);
	const int label_w = MeasureText("GAS", small_font);
	const int content_w = label_w + gap + value_w + gap + unit_w;

	// 贴住右下角（留 30 / 26 的边距）
	// Anchored to the bottom right corner
	const int x = SCREEN_WIDTH - 30 - content_w;
	const int y = SCREEN_HEIGHT - 26 - big_font;

	// 半透明底框，跟着一起淡出
	// Dark box behind it, fading out with the text
	DrawRectangle(x - 12, y - 8, content_w + 24, big_font + 16, Fade(Color{ 0, 0, 0, 170 }, alpha));
	DrawRectangleLinesEx(Rectangle{ (float)(x - 12), (float)(y - 8), (float)(content_w + 24), (float)(big_font + 16) },
		2.0f, Fade(Color{ 60, 255, 215, 255 }, alpha * 0.8f));

	DrawText("GAS", x, y + (big_font - small_font) - 4, small_font,
		Fade(Color{ 200, 255, 240, 255 }, alpha * 0.85f));
	DrawText(value_text, x + label_w + gap, y, big_font, Fade(Color{ 60, 255, 215, 255 }, alpha));
	DrawText(unit, x + label_w + gap + value_w + gap, y + (big_font - small_font) - 4, small_font,
		Fade(Color{ 200, 255, 240, 255 }, alpha * 0.75f));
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

	// 吃到 gas 的 0.8 秒内：数字变青绿、变大一点，表示它刚刚被加上去了
	// During 0.8 s after a pickup: the readout turns teal and bigger
	if (gas_flash > 0.0f)
	{
		DrawText(TextFormat("%3d km/h", (int)roundf(km_h)), 20, SCREEN_HEIGHT - 64, 44,
			Color{ 60, 255, 215, 255 });
	}
	else
	{
		DrawText(TextFormat("%3d km/h", (int)roundf(km_h)), 20, SCREEN_HEIGHT - 60, 40, RAYWHITE);
	}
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

	// 右上角：幽灵对手的实时排名
	// Top right: live ranking of the ghosts
	if (race_state == RaceState::RACING && player_position > 0)
		DrawGhostPanel();

	// Nitro bar
	int bar_x = 20;
	int bar_y = SCREEN_HEIGHT - 95;
	int bar_width = 200;
	int bar_height = 16;
	float fill = car->GetNitro() / Car::nitro_capacity;
	// 刚吃到 gas：整条氮气条变青绿、描边加粗，一眼就能看到它涨了
	// Right after a pickup: the whole bar turns teal with a thicker border
	const bool nitro_hot = (gas_flash > 0.0f);
	const Color nitro_text = nitro_hot ? Color{ 60, 255, 215, 255 } : RAYWHITE;
	const Color nitro_fill = car->IsUsingNitro() ? ORANGE : (nitro_hot ? Color{ 60, 255, 215, 255 } : SKYBLUE);
	const Color nitro_edge = nitro_hot ? Color{ 60, 255, 215, 255 } : RAYWHITE;

	DrawText(TextFormat("NITRO  %d/%d", (int)roundf(car->GetNitro()), (int)Car::nitro_capacity),
		bar_x, bar_y - 22, 20, nitro_text);
	DrawRectangle(bar_x, bar_y, bar_width, bar_height, Color{ 0, 0, 0, 150 });
	DrawRectangle(bar_x, bar_y, (int)(bar_width * fill), bar_height, nitro_fill);
	DrawRectangleLinesEx(Rectangle{ (float)bar_x, (float)bar_y, (float)bar_width, (float)bar_height },
		nitro_hot ? 3.0f : 1.0f, nitro_edge);

	// 右下角：吃到 gas 的数值（屏幕坐标，跟着 HUD 一起画）
	// Bottom right: the value of the gas pickup (screen pixels, drawn with the HUD)
	DrawGasFloatingTexts();
	// Start of the race
	if (race_state == RaceState::WAITING)
	{
		const char* text = "PRESS SPACE TO START";
		int font_size = 50;
		int y = SCREEN_HEIGHT / 2 - 150;
		DrawRectangle(0, y - 20, SCREEN_WIDTH, font_size + 40, Color{ 0, 0, 0, 150 });
		DrawText(text, (SCREEN_WIDTH - MeasureText(text, font_size)) / 2, y, font_size, YELLOW);

		const char* hint = "P: controls     M: change mode";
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

	// Menu to choose the mode
	if (race_state == RaceState::MODE_SELECT)
		DrawModeMenu();

	// On top of everything
	if (show_help && race_state != RaceState::FINISHED)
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
		{ "M", "Change mode (before the start)" },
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
{}
