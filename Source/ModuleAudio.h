#pragma once

#include "Module.h"

#define MAX_SOUNDS	16
#define MAX_LOOPS	8
#define DEFAULT_MUSIC_FADE_TIME 2.0f

class ModuleAudio : public Module
{
public:

	ModuleAudio(Application* app, bool start_enabled = true);
	~ModuleAudio();

	bool Init();
	bool CleanUp();
	update_status Update();

	// Play a music file
	bool PlayMusic(const char* path, float fade_time = DEFAULT_MUSIC_FADE_TIME);
	void StopMusic();
	void SetMusicLevel(float volume, float pitch = 1.0f);

	// Load a sound in memory
	unsigned int LoadFx(const char* path);

	// Play a previously loaded sound
	bool PlayFx(unsigned int fx, int repeat = 0);

	void StopFx(unsigned int fx);
	void SetFxVolume(unsigned int fx, float volume);
	void SetFxPitch(unsigned int fx, float pitch);

	unsigned int LoadLoop(const char* path);
	void PlayLoop(unsigned int id);
	void StopLoop(unsigned int id);
	void SetLoopLevel(unsigned int id, float volume, float pitch = 1.0f);

private:

	Music music;
	Sound fx[MAX_SOUNDS];
    unsigned int fx_count;

	Music loops[MAX_LOOPS];
	unsigned int loop_count;
};
