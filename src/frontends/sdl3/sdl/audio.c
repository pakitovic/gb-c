/*
 * audio.c - the audio stream the loop paces against (app.h;
 * docs/research/phase-9.md, P2, D6, D19).
 *
 * The output module runs at 48,000 Hz, stereo, signed 16-bit; SDL's
 * stream converts when the device runs at another rate (D19). The queue
 * the loop measures is what the stream holds and the device has not
 * played yet (SDL_GetAudioStreamQueued()), so the device is the only
 * clock: the loop runs frames while it holds less than its target
 * (../loop/loop.h). Pause, an empty rewind buffer or no ROM stop the
 * frames, and the stream drains to silence (D19).
 *
 * With no audio device (none present, or the system refuses one) the
 * queue is simulated: it drains at 48,000 frames a second of SDL's
 * monotonic clock, so the player still runs at the right speed, silent.
 * That clock only paces the loop; the core never sees it (D23).
 *
 * On a Four Player Adapter the stream is the first console's, for them
 * all, and plays the active one (four.c).
 */
#include "app.h"

#define BYTES_PER_FRAME 4 /* stereo, 16-bit */

void gbs_audio_init(gbs_app *app)
{
    SDL_AudioSpec spec;

    spec.format = SDL_AUDIO_S16;
    spec.channels = 2;
    spec.freq = (int)GBF_AUDIO_RATE;
    app->stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
                                            &spec, NULL, NULL);
    if (app->stream == NULL) {
        SDL_Log("gb-c: no audio device (%s); running silent", SDL_GetError());
        gbs_error(app, "No audio device:\nrunning silent");
    } else {
        (void)SDL_ResumeAudioStreamDevice(app->stream);
    }
    app->silent_ns = SDL_GetTicksNS();
    app->silent_queued = 0;
    gbs_audio_apply_options(app);
}

void gbs_audio_quit(gbs_app *app)
{
    if (app->stream != NULL)
        SDL_DestroyAudioStream(app->stream);
}

/* Master volume and mute (D13) are the stream's gain: after the output
 * module, outside the emulated state. */
void gbs_audio_apply_options(gbs_app *app)
{
    float gain = app->options.mute ? 0.0f : (float)app->options.volume / 100.0f;

    if (app->stream != NULL)
        (void)SDL_SetAudioStreamGain(app->stream, gain);
}

/* SameBoy empties the queue when fast forward starts or stops
 * (GB_audio_clear_queue(), SDL/main.c). */
void gbs_audio_clear(gbs_app *app)
{
    app = gbs_screen(app);
    if (app->stream != NULL)
        (void)SDL_ClearAudioStream(app->stream);
    app->silent_queued = 0;
}

size_t gbs_audio_queued(void *user)
{
    gbs_app *app = gbs_screen(user);
    uint64_t now, played;
    int bytes;

    if (app->stream != NULL) {
        bytes = SDL_GetAudioStreamQueued(app->stream);
        return bytes > 0 ? (size_t)bytes / BYTES_PER_FRAME : 0u;
    }
    now = SDL_GetTicksNS();
    played = (now - app->silent_ns) * GBF_AUDIO_RATE / SDL_NS_PER_SECOND;
    if (played > 0u) {
        /* Advance the clock by what was played, keeping the remainder. */
        app->silent_ns += played * SDL_NS_PER_SECOND / GBF_AUDIO_RATE;
        app->silent_queued = played >= app->silent_queued
                                 ? 0u
                                 : app->silent_queued - (size_t)played;
    }
    return app->silent_queued;
}

void gbs_audio_push(void *user, const int16_t *samples, size_t frames)
{
    gbs_app *app = gbs_screen(user);

    /* On the adapter only the active console is heard (four.c, B4). */
    if (gbs_active(app) != user)
        return;
    if (app->stream != NULL)
        (void)SDL_PutAudioStreamData(app->stream, samples,
                                     (int)(frames * BYTES_PER_FRAME));
    else
        app->silent_queued += frames;
}
