#ifndef BOF_JUKEBOX_H
#define BOF_JUKEBOX_H

/* Jukebox (M15, src/bof_jukebox.c, docs/JUKEBOX.md): the game's own sound driver, loaded from the player's ROM into a
 * private second SPC700 + S-DSP, plays any song without running the game. Used by the Esc menu's Jukebox page, the
 * launcher's --jukebox stream and the --render-ui-sounds WAVs. Nothing ROM-derived is stored in the repository. */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct BofJb BofJb;

/* Boots the driver, the field sound effects and the shared samples from the ROM (copier header allowed).
 * NULL on failure, with the reason in err. */
BofJb *BofJbCreate(const uint8_t *rom, size_t size, char *err, size_t errcap);
void BofJbFree(BofJb *jb);
/* Upload and start song $10-$44 (the game's own $0A:DDDE path). 0 on success. */
int BofJbPlaySong(BofJb *jb, int song);
/* One driver command as the game's NMI sends it ($00:8463): sound effects $01-$EF, $F0-$F8 (rate is for $F6). */
int BofJbCommand(BofJb *jb, uint8_t cmd, uint16_t rate);
/* Render `frames` native S-DSP samples (~32 kHz stereo s16, interleaved). */
void BofJbRender(BofJb *jb, int16_t *out, int frames);
/* Times the playing song has jumped back to its loop point (0 before the first loop). */
int BofJbLoops(const BofJb *jb);
/* Native samples rendered since the song started. */
uint64_t BofJbPosition(const BofJb *jb);
/* Every voice is silent (envelopes at zero): a jingle or a sound effect has finished. */
int BofJbSilent(const BofJb *jb);

/* Song facts. */
int BofJbIsJingle(int song);            /* plays once and ends on silence (jingles and three story songs) */
/* Our own description of where the song plays (NULL for songs the jukebox does not list). */
const char *BofJbSongName(int song);

/* Host: keep the ROM (on_rom_loaded), add the Esc menu's Jukebox page (on_machine_ready),
 * settings_menu_audio (nonzero while a song plays in the menu). */
void BofJukeboxOnRomLoaded(const uint8_t *rom, size_t size);
void BofJukeboxOnMachineReady(void);
int BofJukeboxMenuAudio(void);

/* Command-line modes, before the host starts: --jukebox, --render-ui-sounds. Returns -1 when argv asks for neither,
 * otherwise the process exit code. */
int BofJukeboxMain(int argc, char **argv);

#ifdef __cplusplus
}
#endif

#endif
