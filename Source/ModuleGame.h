#pragma once

#include "Globals.h"
#include "Module.h"
#include "TileMap.h"
#include "Car.h"

#include "raylib.h"
#include <string>

class ModuleGame : public Module
{
public:
	ModuleGame(Application* app, bool start_enabled = true);
	~ModuleGame();

	bool Start();
	update_status PreUpdate();
	update_status Update();
	update_status PostUpdate();
	bool CleanUp();

	void OnCollision(PhysBody* bodyA, PhysBody* bodyB) override;

private:
	// Start positions from the "Inicio" layer, sorted from the closest to the finish line to the farthest
	void FindStartPositions();
	void ResetCar();

	// Position of the car (center, world pixels)车辆位置
	Vector2 CarPosition() const;

	// One lap = the car crosses the finish line ("Meta") / 单圈判定：穿过终点线
	void CheckLapFinish();

	// Text of the time in the format "minutes:seconds.milliseconds"时间格式化
	static const char* FormatLapTime(float seconds);

	// Place of the two buttons of the results screen (screen pixels)结算界面中两个按钮的布局
	void LayoutResultButtons();

	// Results screen: big lap time + RESTART / QUIT buttons结算界面
	void DrawResultsScreen();
	// Best record: name + time, saved in "highscore.txt"最佳成绩存档
	void LoadBestRecord();
	bool SaveBestRecord() const;
	void SubmitRecord();

	// Floor with lines: helps to see that the car moves
	void DrawGround() const;

	// Collision lines of the walls (wall_lines)
	void DrawWalls() const;
	void DrawHud();

	// Box in the middle of the screen with the controls (key P)
	void DrawHelp() const;
	void UpdateCamera();

public:
	TileMap map;

	// Smooth lines built from the tiles of the "Muros" layer (pixels)
	// The same lines are drawn and used for the collisions
	std::vector<std::vector<Vector2>> wall_lines;

	// Static body with all the walls
	PhysBody* walls;

	Car* car;

	// Images of the player's car
	CarSkin player_skin;

	// P shows / hides the controls
	bool show_help;

	// Grid positions (pixels, center of the car), sorted: [0] is the closest to the finish line
	// The player always starts in the last one. The others are for the bots (later)
	std::vector<Vector2> start_positions;

	// WAITING: until the player presses SPACE
	// COUNTDOWN: 3, 2, 1... the car can not move
	// RACING: from the GO
	enum class RaceState
	{
		WAITING,
		COUNTDOWN,
		RACING,
		FINISHED
	};
	RaceState race_state;
	float countdown; // seconds left until GO
	float go_timer;  // seconds the "GO!" stays on the screen
	unsigned int countdown_fx;

	// Lap timer单圈计时器
	float start_time;   // GetTime() when the race starts (the GO)比赛开始
	float lap_time;     // seconds of the finished lap已完成单圈所用的时间

	// Distance driven in this lap: avoids a "lap" by moving back and forth本圈行驶距离
	float distance_travelled;
	Vector2 last_car_position;
	bool has_last_position;

	// Finish line: bounds of the "Meta" layer (the checkered line), in pixels终点线：“Meta”图层的边界
	Rectangle finish_line;
	bool has_finish_line;
	bool finish_line_horizontal;   // true: the line goes from left to right 终点线是否为水平方向

	// Buttons of the results screen (screen pixels)// 结算界面上的按钮
	Rectangle restart_button;
	Rectangle quit_button;

	// 结算页输入的名字
	// Name typed on the results screen
	std::string player_name;
	bool name_submitted;   // ENTER pressed: the record is compared / saved 已按回车保存
	bool record_beaten;    // this lap is faster than the saved one 是否超过上一位玩家

	// 上一次的最佳成绩
	// Best record of the previous games
	std::string best_name;
	float best_time;
	bool has_best;
};
