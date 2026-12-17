#pragma once

#include "Globals.h"
#include "Module.h"
#include "TileMap.h"
#include "Car.h"

#include "raylib.h"
#include <string>
#include <vector>

// 幽灵对手的数量 = 排行榜前 4 名（加上你一共 5 行）
// Number of ghost rivals = the top 4 of the leaderboard (5 rows with you)
#define GHOST_COUNT 4

class ModuleGame : public Module
{
public:
	// 排名表的一行
	// One row of the ranking (declared before the methods that use it)
	struct RankingRow
	{
		float time;   // 这一行的时间
		int ghost;    // -1 = 你自己，0..2 = 幽灵的下标
	};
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
	void ResetCar(bool show_menu = false);      // show_menu: go to the mode menu instead of the start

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

	// Leaderboard: the best times of the players, saved in "highscore.txt"排行榜存档
	void LoadBestRecord();
	bool SaveBestRecord() const;
	void SubmitRecord();
	// Time trial. The ghost is the replay of the best lap of the leaderboard (saved in "ghost.dat")
	void LoadReplay();
	void SaveReplay() const;
	void RecordReplay();
	bool GetReplaySample(float t, CarSample& out) const;
	void DrawReplayGhost() const;

	// NOVA: menu to choose the mode before the start
	void UpdateModeMenu();
	void DrawModeMenu() const;
	// 幽灵对手（影子计时赛）：生成成绩 / 实时名次 / 排行榜 / 右上角面板 / 结算页表格
	// Ghost rivals (ghost time attack): times, live ranking, table, panel
	void CreateGhosts();
	void UpdateGhostRanking();
	void BuildRanking(std::vector<RankingRow>& rows) const;
	static const char* FormatGap(float seconds);
	void DrawGhostPanel();
	void DrawRankingTable(int center_x, int y);

	// 道具：gas 图层上的加油点（读图层位置 / 触碰判定 / 绘制 / "+14" 飘字）
	// Pickups: the gas cells of the "gas" layer (load / touch / draw / floating text)
	void LoadGasPickups();
	void UpdateGasPickups(float dt);
	void DrawGas();
	void DrawGasFloatingTexts();

	// Floor with lines: helps to see that the car moves
	void DrawGround() const;

	// Collision lines of the walls (wall_lines)
	void DrawWalls() const;
	void DrawHud();

	// Box in the middle of the screen with the controls (key P)
	void DrawHelp() const;
	void UpdateCamera();

	void UpdateEngineSound(float dt);
	void UpdateSkidSound(float dt);
	void UpdateCrashSound(float dt);
	void UpdateNitroSound(float dt);
	void StopNitroSound();
	void UpdateBackgroundMusic(float dt);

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
	// 道具 gas：图层每个格子 = 一个加油点
	// Gas pickups: one cell of the "gas" layer = one pickup
	struct GasPopup
	{
		Vector2 position;   // 世界坐标（跟着车走的那一点）
		float value;        // 显示的数字（km/h）
		float speed_gain;   // 顺带加的车速
		float timer;        // 还能显示多久
	};
	float gas_flash;
	Texture2D gas_texture;
	std::vector<Vector2> gas_positions;
	std::vector<bool> gas_taken;
	std::vector<GasPopup> gas_popups;

	// Grid positions (pixels, center of the car), sorted: [0] is the closest to the finish line
	// The player always starts in the last one. The others are for the bots (later)
	std::vector<Vector2> start_positions;

	// WAITING: until the player presses SPACE
	// COUNTDOWN: 3, 2, 1... the car can not move
	// RACING: from the GO
	enum class RaceState
	{
		MODE_SELECT,	// menu to choose normal / time trial
		WAITING,
		COUNTDOWN,
		RACING,
		FINISHED
	};
	RaceState race_state;
	float countdown; // seconds left until GO
	float go_timer;  // seconds the "GO!" stays on the screen
	unsigned int countdown_fx;
	unsigned int engine_fx;
	float engine_volume;
	unsigned int skid_loop;
	float skid_volume;
	unsigned int music_loop;
	float music_volume;
	bool music_playing;
	unsigned int goal_fx;
	unsigned int crash_fx[3];
	int last_crash;
	float crash_cooldown;
	unsigned int nitro_start_fx;
	unsigned int nitro_loop;
	float nitro_volume;
	float nitro_time;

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

	bool time_trial;                    // mode chosen in the menu: false = normal, true = time trial
	std::vector<CarSample> run_replay;  // the lap that is being driven
	std::vector<CarSample> best_replay; // the ghost: the lap of the best time
	float replay_time;                  // lap time of the ghost
	bool has_replay;                    // the ghost is ready to be used

	// 排行榜：真实玩家的最好成绩（从快到慢，每个名字只保留最好的一次）
	// Leaderboard: best time of every real player (fastest first, one entry per name)
	struct ScoreEntry
	{
		std::string name;
		float time;
	};
	std::vector<ScoreEntry> leaderboard;

	// 上一次的最佳成绩（= 排行榜第 1 名）
	// Best record of the previous games (= first of the leaderboard)
	std::string best_name;
	float best_time;
	bool has_best;

	// 上一位玩家的成绩（覆盖前先存下来，结算页用来算差值）
	// Record of the previous player (kept before overwriting, to show the difference)
	std::string prev_best_name;
	float prev_best_time;
	bool has_prev_best;

	// 幽灵对手
	// Ghost rivals
	std::string ghost_name[GHOST_COUNT]; // 排行榜上的名字（不够 4 个时用默认名字）
	float ghost_time[GHOST_COUNT];   // 它的整圈成绩（已排序：[0] 最快）
	float ghost_live[GHOST_COUNT];   // 它在你当前位置的分段时间
	float ghost_gap[GHOST_COUNT];    // >0 落后它，<0 领先它
	float lap_length;                // 一圈的长度（像素）
	bool has_lap_length;
	int player_position;             // 1..4，0 = 还没开始排名
	int last_position;               // 上一帧的名次（用来判断有没有超车）
	float position_flash;            // 超车后高亮的剩余时间
};
