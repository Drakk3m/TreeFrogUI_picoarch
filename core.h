#ifndef _CORE_H__
#define _CORE_H__

#include "cheat.h"
#include "content.h"
#include "libretro.h"
#include "main.h"

struct core_cbs {
	bool initialized;
	void *handle;
	void (*retro_init)(void);
	void (*retro_deinit)(void);
	void (*retro_api_version)(void);
	void (*retro_get_system_info)(struct retro_system_info *info);
	void (*retro_get_system_av_info)(struct retro_system_av_info *info);
	void (*retro_set_controller_port_device)(unsigned port, unsigned device);
	void (*retro_reset)(void);
	void (*retro_run)(void);
	size_t (*retro_serialize_size)(void);
	bool (*retro_serialize)(void *data, size_t size);
	bool (*retro_unserialize)(const void *data, size_t size);
	void (*retro_cheat_reset)(void);
	void (*retro_cheat_set)(unsigned index, bool enabled, const char *code);
	bool (*retro_load_game)(const struct retro_game_info *game);
	bool (*retro_load_game_special)(unsigned game_type, const struct retro_game_info *info, size_t num_info);
	void (*retro_unload_game)(void);
	unsigned (*retro_get_region)(void);
	void *(*retro_get_memory_data)(unsigned id);
	size_t (*retro_get_memory_size)(unsigned id);
	retro_audio_buffer_status_callback_t retro_audio_buffer_status;
};

extern struct core_cbs current_core;
extern char core_path[MAX_PATH];
extern struct content *content;
extern struct cheats *cheats;

extern double sample_rate;
extern double frame_rate;
extern char core_lib_name[64];
extern char core_lib_version[32];
extern double aspect_ratio;
extern unsigned audio_buffer_size_override;
extern int state_slot;
extern int resume_slot;

void config_file_name(char *buf, size_t len, int is_game);
void save_relative_path(char *buf, size_t len, const char *basename);

void sram_read(void);
void sram_write(void);
void sram_autosave(void);

bool state_allowed(void);
void state_file_name(char *name, size_t size, int slot);
void save_game_screenshot(void);
int pa_state_read(void);
int pa_state_write(void);
int state_resume(void);

unsigned disc_get_count(void);
unsigned disc_get_index(void);
bool disc_switch_index(unsigned index);
bool disc_replace_index(unsigned index, const char *content_path);

void core_extract_name(const char* core_file, char *buf, size_t len);
bool core_ra_buffer_environment(unsigned command, void *data);
void *core_load_library(const char *path, int flags);
void core_close_library(void *handle);
int core_open(const char *corefile, const char* tag_name);
void core_load(void);
int core_load_content(struct content *content);
void core_apply_cheats(struct cheats *cheats);
void core_unload_content(void);
const char **core_extensions(void);
void core_unload(void);
void core_frame_time_tick(void);
void core_run_forward_frame(void);
void core_ra_audio_starvation(void);
bool core_restore_state(const void *data, size_t size);
void core_reset_game(void);
void core_render_rewind_frame(void);

#endif
