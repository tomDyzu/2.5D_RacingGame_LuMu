#include "Globals.h"
#include "Application.h"
#include "ModuleAudio.h"

#include "raylib.h"

#define MAX_FX_SOUNDS   64

ModuleAudio::ModuleAudio(Application* app, bool start_enabled) : Module(app, start_enabled)
{
	fx_count = 0;
	loop_count = 0;
	music = Music{ 0 };
}

// Destructor
ModuleAudio::~ModuleAudio()
{}

// Called before render is available
bool ModuleAudio::Init()
{
	LOG("Loading Audio Mixer");
	bool ret = true;

    LOG("Loading raylib audio system");

    InitAudioDevice();

	return ret;
}

// Called before quitting
bool ModuleAudio::CleanUp()
{
	LOG("Freeing sound FX, closing Mixer and Audio subsystem");

    // Unload sounds
	for (unsigned int i = 0; i < fx_count; i++)
	{
		UnloadSound(fx[i]);
	}

    // Unload music
	if (IsMusicReady(music))
	{
		StopMusicStream(music);
		UnloadMusicStream(music);
	}

	for (unsigned int i = 0; i < loop_count; i++)
	{
		StopMusicStream(loops[i]);
		UnloadMusicStream(loops[i]);
	}
	loop_count = 0;

    CloseAudioDevice();

	return true;
}

update_status ModuleAudio::Update()
{
	UpdateMusicStream(music);
	for (unsigned int i = 0; i < loop_count; i++)
	{
		UpdateMusicStream(loops[i]);
	}
	return UPDATE_CONTINUE;
}

void ModuleAudio::StopMusic()
{
	if (IsMusicReady(music))
	{
		StopMusicStream(music);
		UnloadMusicStream(music);
		music = Music{ 0 };
	}
}

void ModuleAudio::SetMusicLevel(float volume, float pitch)
{
	if (IsMusicReady(music))
	{
		SetMusicVolume(music, volume);
		SetMusicPitch(music, pitch);
	}
}

// Play a music file
bool ModuleAudio::PlayMusic(const char* path, float fade_time)
{
	if(IsEnabled() == false)
		return false;

	bool ret = true;
	
	StopMusic();
    music = LoadMusicStream(path);
    
    PlayMusicStream(music);

	LOG("Successfully playing %s", path);

	return ret;
}

// Load WAV
unsigned int ModuleAudio::LoadFx(const char* path)
{
	if(IsEnabled() == false)
		return 0;

	unsigned int ret = 0;

	Sound sound = LoadSound(path);

	if(sound.stream.buffer == NULL)
	{
		LOG("Cannot load sound: %s", path);
	}
	else
	{
        fx[fx_count++] = sound;
		ret = fx_count;
	}

	return ret;
}

// Play WAV
bool ModuleAudio::PlayFx(unsigned int id, int repeat)
{
	if (IsEnabled() == false || id == 0 || id > fx_count)
		return false;               

	PlaySound(fx[id - 1]);          
	return true;
}                                   

// Stop WAV
void ModuleAudio::StopFx(unsigned int id)
{
	if (IsEnabled() && id > 0 && id <= fx_count)
		StopSound(fx[id - 1]);
}

void ModuleAudio::SetFxVolume(unsigned int id, float volume)
{
	if (IsEnabled() && id > 0 && id <= fx_count)
		SetSoundVolume(fx[id - 1], volume);
}

void ModuleAudio::SetFxPitch(unsigned int id, float pitch)
{
	if (IsEnabled() && id > 0 && id <= fx_count)
		SetSoundPitch(fx[id - 1], pitch);
}

unsigned int ModuleAudio::LoadLoop(const char* path)
{
	if (IsEnabled() == false || loop_count >= MAX_LOOPS)
		return 0;

	Music loop = LoadMusicStream(path);

	if (!IsMusicReady(loop))
	{
		LOG("Cannot load loop: %s", path);
		return 0;
	}

	loop.looping = true;
	SetMusicVolume(loop, 0.0f);
	loops[loop_count++] = loop;

	return loop_count;
}

void ModuleAudio::PlayLoop(unsigned int id)
{
	if (IsEnabled() && id > 0 && id <= loop_count)
		PlayMusicStream(loops[id - 1]);
}

void ModuleAudio::StopLoop(unsigned int id)
{
	if (IsEnabled() && id > 0 && id <= loop_count)
		StopMusicStream(loops[id - 1]);
}

void ModuleAudio::SetLoopLevel(unsigned int id, float volume, float pitch)
{
	if (IsEnabled() && id > 0 && id <= loop_count)
	{
		SetMusicVolume(loops[id - 1], volume);
		SetMusicPitch(loops[id - 1], pitch);
	}
}