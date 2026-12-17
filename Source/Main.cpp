#include "Application.h"
#include "Globals.h"

#include "raylib.h"

#include <stdlib.h>
#include <string>

// Files the game can not start without (relative to the game folder)
static const char* REQUIRED_FILES[] = {
	"Assets/Mapa_Tiled/racing_circuit_F1_Shanghai.tmx",
	"Assets/Texture/car_body.png",
	"Assets/Texture/tire_left.png",
	"Assets/Texture/tire_right.png",
};

// All the paths of the game are relative ("Assets/...", "highscore.txt"): they only work
// when the program runs from the folder that has the "Assets" folder.
// Double click on the .exe of Build\PhysicsGame\Release\Win32 runs it from there, so we look
// for "Assets" in the folder of the .exe and in the folders above it, and move there.
static bool FindGameFolder()
{
	if (DirectoryExists("Assets"))
		return true;

	std::string dir = GetApplicationDirectory(); // ends with '\' or '/'
	for (int level = 0; level < 6 && !dir.empty(); ++level)
	{
		if (DirectoryExists((dir + "Assets").c_str()))
		{
			ChangeDirectory(dir.c_str());
			return true;
		}

		// One folder up: remove the last separator and the name before it
		dir.pop_back();
		size_t slash = dir.find_last_of("\\/");
		if (slash == std::string::npos)
			break;
		dir = dir.substr(0, slash + 1);
	}
	return false;
}

// Small window with an error, instead of closing without saying anything.
// Uses the game window if it is already open
static void ShowStartupError(const char* line1, const char* line2)
{
	bool own_window = !IsWindowReady();
	if (own_window)
		InitWindow(900, 260, TITLE);
	SetTargetFPS(30);

	while (!WindowShouldClose())
	{
		BeginDrawing();
		ClearBackground(Color{ 30, 30, 30, 255 });
		DrawText("THE GAME CAN NOT START", 30, 30, 30, RED);
		DrawText(line1, 30, 90, 20, RAYWHITE);
		DrawText(line2, 30, 125, 20, RAYWHITE);
		DrawText("Copy the \"Assets\" folder (and highscore.txt) next to PhysicsGame.exe", 30, 175, 20, LIGHTGRAY);
		DrawText("Press ESC to close", 30, 215, 20, GRAY);
		EndDrawing();
	}

	CloseWindow();
}

enum main_states
{
	MAIN_CREATION,
	MAIN_START,
	MAIN_UPDATE,
	MAIN_FINISH,
	MAIN_EXIT
};

int main(int argc, char ** argv)
{
	LOG("Starting game '%s'...", TITLE);

	int main_return = EXIT_FAILURE;
	main_states state = MAIN_CREATION;
	Application* App = NULL;

	// Find the folder with "Assets" and check the files the game needs
	FindGameFolder();
	LOG("Game folder: %s", GetWorkingDirectory());

	for (const char* file : REQUIRED_FILES)
	{
		if (!FileExists(file))
		{
			LOG("Missing file: %s", file);
			ShowStartupError("This file is missing:", file);
			return EXIT_FAILURE;
		}
	}

	while (state != MAIN_EXIT)
	{
		switch (state)
		{
		case MAIN_CREATION:

			LOG("-------------- Application Creation --------------");
			App = new Application();
			state = MAIN_START;
			break;

		case MAIN_START:

			LOG("-------------- Application Init --------------");
			if (App->Init() == false)
			{
				LOG("Application Init exits with ERROR");
				ShowStartupError("Something could not be loaded when the game started.",
					TextFormat("Game folder: %s", GetWorkingDirectory()));
				state = MAIN_EXIT;
			}
			else
			{
				state = MAIN_UPDATE;
				LOG("-------------- Application Update --------------");
			}

			break;

		case MAIN_UPDATE:
		{
			int update_return = App->Update();

			if (update_return == UPDATE_ERROR)
			{
				LOG("Application Update exits with ERROR");
				state = MAIN_EXIT;
			}

			if (update_return == UPDATE_STOP)
				state = MAIN_FINISH;
		}
			break;

		case MAIN_FINISH:

			LOG("-------------- Application CleanUp --------------");
			if (App->CleanUp() == false)
			{
				LOG("Application CleanUp exits with ERROR");
			}
			else
				main_return = EXIT_SUCCESS;

			state = MAIN_EXIT;

			break;

		}
	}

	delete App;
	LOG("Exiting game '%s'...\n", TITLE);
	return main_return;
}